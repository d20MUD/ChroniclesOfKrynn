/**************************************************************************
 *  File: fight.c                                      Part of LuminariMUD *
 *  Usage: Combat system.                                                  *
 *                                                                         *
 *  All rights reserved.  See license for complete information.            *
 *                                                                         *
 *  Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University *
 *  CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.               *
 **************************************************************************/

#define __FIGHT_C__

#include "conf.h"
#include "monster_area.h"
#include "epic_destiny_effects.h"
#include "account.h"
#include "sysdep.h"
#include <sys/file.h>
#include "legendary_effects.h"
#include "legendary_techniques.h"
#include "legendary_foundations.h"
#include "legendary_equipment.h"
#include "legendary_earnings.h"
#include "structs.h"
#include "oracle.h"
#include "spell_batch_final.h"
#include "religion.h"
#include "class_improvements.h"
#include "clan_enchant.h"
#include "clan_sources.h"
#include "epic_destiny_runtime.h"
#include "utils.h"
#include "epic_feats3.h"
#include "epic_feats2.h"
#include "epic_feats.h"
#include "mob_utils.h"
#include "epic_magic.h"
#include "comm.h"
#include "handler.h"
#include "interpreter.h"
#include "db.h"
#include "spells.h"
#include "screen.h"
#include "constants.h"
#include "dg_scripts.h"
#include "act.h"
#include "class.h"
#include "bloodlines.h"
#include "fight.h"
#include "shop.h"
#include "quest.h"
#include "mud_event.h"
#include "spec_procs.h"
#include "clan.h"
#include "treasure.h"
#include "mudlim.h"
#include "spec_abilities.h"
#include "feats.h"
#include "actions.h"
#include "actionqueues.h"
#include "craft.h"
#include "assign_wpn_armor.h"
#include "perks.h"
#include "perks.h"
#include "grapple.h"
#include "alchemy.h"
#include "missions.h"
#include "hunts.h"
#include "domains_schools.h"
#include "staff_events.h" /* for staff events!  prisoner no xp penalty! */
#include "assign_wpn_armor.h"
#include "evolutions.h"
#include "backgrounds.h"
#include "mob_spells.h"
#include "perks.h"
#include "routing.h"
#include "movement_cost.h"
#include "crafting_new.h"
#include "crafting_new.h"

/* toggle for debug mode
   true = annoying messages used for debugging
   false = normal gameplay */
#define DEBUGMODE FALSE

/* return results from hit() */
#define HIT_MISS 0
#define HIT_RESULT_ACTION -1
#define HIT_NEED_RELOAD -2
/* vnum of special mobile:  the prisoner */
#define THE_PRISONER 113750
#define DRACOLICH_PRISONER 113751
#define CELESTIAL_LEVIATHAN 13700

/* local global */
struct obj_data *last_missile = NULL;

/* Stack-scoped shot context keeps the final arrow's bonuses available after it
 * leaves the pouch, and isolates nested attacks triggered by combat procs. */
struct ranged_shot_context
{
  struct char_data *attacker;
  struct obj_data *projectile;
  bool unlimited;
  struct ranged_shot_context *previous;
  struct obj_data *extra_projectile;
  bool extra_unlimited, manyshot, resolving_extra;
  bool thrown, thrown_used;
  struct obj_data *throwing_source;
  struct obj_data throwing_profile;
};
static struct ranged_shot_context *current_shot = NULL;

struct obj_data *active_throwing_weapon(struct char_data *ch)
{
  if (!current_shot || current_shot->attacker != ch || !current_shot->thrown)
    return NULL;
  if (current_shot->throwing_source && GET_OBJ_TYPE(current_shot->throwing_source) == ITEM_WEAPON)
    return current_shot->throwing_source;
  return &current_shot->throwing_profile;
}

/* Transient shots use plain names in combat; their supply keeps its count. */
bool is_ranged_projectile(const struct obj_data *obj)
{
  struct ranged_shot_context *context;
  if (!obj)
    return FALSE;
  for (context = current_shot; context; context = context->previous)
    if (context->projectile == obj || context->extra_projectile == obj)
      return TRUE;
  return FALSE;
}

void forget_ranged_projectile(struct obj_data *obj)
{
  struct ranged_shot_context *context;
  for (context = current_shot; context; context = context->previous)
  {
    if (context->projectile == obj)
      context->projectile = NULL;
    if (context->extra_projectile == obj)
      context->extra_projectile = NULL;
    if (context->throwing_source == obj)
      context->throwing_source = NULL;
  }
  if (last_missile == obj)
    last_missile = NULL;
}

static struct obj_data *ranged_ammunition(struct char_data *ch)
{
  if (current_shot && current_shot->attacker == ch)
  {
    if (current_shot->resolving_extra && current_shot->extra_projectile)
      return current_shot->extra_projectile;
    if (current_shot->projectile)
      return GET_OBJ_TYPE(current_shot->projectile) == ITEM_MISSILE ? current_shot->projectile
                                                                    : NULL;
  }
  if (can_fire_ammo(ch, TRUE))
  {
    struct obj_data *supply =
        THROWING(ch) ? get_throwing_source(ch)
                     : (GET_EQ(ch, WEAR_AMMO_POUCH) ? GET_EQ(ch, WEAR_AMMO_POUCH)->contains : NULL);
    return supply && GET_OBJ_TYPE(supply) == ITEM_MISSILE ? supply : NULL;
  }
  return NULL;
}

bool manyshot_ready(struct char_data *ch, struct obj_data *weapon)
{
  struct obj_data *ammo;
  int available = 0;
  if (!HAS_FEAT(ch, FEAT_MANYSHOT) || !weapon || is_throwing_weapon(ch, weapon) ||
      !GET_EQ(ch, WEAR_AMMO_POUCH) || !has_ammo_in_pouch(ch, weapon, TRUE) ||
      GET_OBJ_VAL(GET_EQ(ch, WEAR_AMMO_POUCH)->contains, 0) != AMMO_TYPE_ARROW)
    return FALSE;
  for (ammo = GET_EQ(ch, WEAR_AMMO_POUCH)->contains; ammo; ammo = ammo->next_content)
  {
    if (GET_OBJ_TYPE(ammo) != ITEM_MISSILE || GET_OBJ_VAL(ammo, 0) != AMMO_TYPE_ARROW)
      continue;
    if (ammunition_is_unlimited(ammo, weapon))
      return TRUE;
    available += GET_OBJ_VAL(ammo, AMMO_VAL_MAX) <= 0
                     ? 1
                     : MIN(2, MAX(0, GET_OBJ_VAL(ammo, AMMO_VAL_QUANTITY)));
    if (available >= 2)
      return TRUE;
  }
  return FALSE;
}

/* Distances are symmetric and per opponent: each mob closes independently. */
struct combat_distance_data
{
  struct char_data *first, *second;
  room_rnum room;
  int distance;
  struct combat_distance_data *next;
};
static struct combat_distance_data *combat_distances = NULL;

static struct combat_distance_data *find_combat_distance(struct char_data *ch,
                                                         struct char_data *victim)
{
  struct combat_distance_data *entry;
  for (entry = combat_distances; entry; entry = entry->next)
    if (entry->room == IN_ROOM(ch) && ((entry->first == ch && entry->second == victim) ||
                                       (entry->first == victim && entry->second == ch)))
      return entry;
  return NULL;
}

/* Query an established separation without choosing an opening combat mode. */
int recorded_combat_distance(struct char_data *ch, struct char_data *victim)
{
  struct combat_distance_data *entry;
  if (!ch || !victim || IN_ROOM(ch) == NOWHERE || IN_ROOM(ch) != IN_ROOM(victim))
    return -1;
  entry = find_combat_distance(ch, victim);
  return entry ? MIN(entry->distance, ROOM_SIZE(IN_ROOM(ch))) : -1;
}

int combat_distance(struct char_data *ch, struct char_data *victim)
{
  struct combat_distance_data *entry;
  struct obj_data *first_weapon, *second_weapon;
  if (!ch || !victim || IN_ROOM(ch) == NOWHERE || IN_ROOM(ch) != IN_ROOM(victim))
    return -1;
  if (ch == victim)
    return 0;
  entry = find_combat_distance(ch, victim);
  if (entry)
    return MIN(entry->distance, ROOM_SIZE(IN_ROOM(ch)));
  first_weapon = is_using_ranged_weapon(ch, TRUE);
  second_weapon = is_using_ranged_weapon(victim, TRUE);
  return ((first_weapon && !ranged_weapon_melee_type(ch, first_weapon)) ||
          (second_weapon && !ranged_weapon_melee_type(victim, second_weapon)))
             ? ROOM_SIZE(IN_ROOM(ch))
             : 0;
}

static void start_combat_distance(struct char_data *ch, struct char_data *victim)
{
  struct combat_distance_data *entry;
  if (!ch || !victim || ch == victim || IN_ROOM(ch) == NOWHERE || IN_ROOM(ch) != IN_ROOM(victim) ||
      find_combat_distance(ch, victim))
    return;
  CREATE(entry, struct combat_distance_data, 1);
  entry->distance = combat_distance(ch, victim);
  entry->first = ch;
  entry->second = victim;
  entry->room = IN_ROOM(ch);
  entry->next = combat_distances;
  combat_distances = entry;
}

/* Departure/extraction clears all pairs; ending combat preserves pairs with
 * opponents who are still fighting this character. */
void clear_combat_distances(struct char_data *ch, bool departing)
{
  struct combat_distance_data **link = &combat_distances, *entry;
  while ((entry = *link) != NULL)
  {
    if ((entry->first == ch || entry->second == ch) &&
        (departing ||
         (FIGHTING(entry->first) != entry->second && FIGHTING(entry->second) != entry->first)))
    {
      *link = entry->next;
      free(entry);
    }
    else
      link = &entry->next;
  }
}

int point_blank_shot_bonus(struct char_data *ch, struct char_data *victim)
{
  int distance = combat_distance(ch, victim);
  return ch && HAS_FEAT(ch, FEAT_POINT_BLANK_SHOT) && distance >= 0 && distance <= 30 ? 1 : 0;
}

int deadly_aim_step(struct char_data *ch)
{
  return ch && HAS_FEAT(ch, FEAT_DEADLY_AIM) && AFF_FLAGGED(ch, AFF_DEADLY_AIM)
             ? 1 + MAX(0, BAB(ch)) / 4
             : 0;
}

/* One effective increment drives both accuracy and maximum weapon range. */
int ranged_weapon_increment(struct char_data *ch, struct obj_data *weapon)
{
  int type, base;
  int increment;
  if (!weapon || GET_OBJ_TYPE(weapon) != ITEM_WEAPON) return 0;
  type = GET_OBJ_VAL(weapon, 0);
  if (type < 0 || type >= NUM_WEAPON_TYPES) return 0;
  base = weapon_list[type].range;
  if (base <= 0) return 0;
  increment = base;
  if (ch && HAS_FEAT(ch, FEAT_FAR_SHOT))
    increment += is_throwing_weapon(ch, weapon) ? base : base / 2;
  return increment;
}

int ranged_range_penalty(struct char_data *ch, struct char_data *victim, struct obj_data *weapon)
{
  int type, increment, distance = combat_distance(ch, victim);
  if (!weapon || GET_OBJ_TYPE(weapon) != ITEM_WEAPON || distance <= 0)
    return 0;
  type = GET_OBJ_VAL(weapon, 0);
  if (type < 0 || type >= NUM_WEAPON_TYPES)
    return 0;
  increment = ranged_weapon_increment(ch, weapon);
  if (increment <= 0)
    return 0;
  return -((distance - 1) / increment) * (HAS_FEAT(ch, FEAT_FAR_SHOT) ? 1 : 2);
}

/* Use the shot snapshot, rather than the pouch head: the last arrow in a
 * stack has already been removed by the time its attack roll is displayed. */
static void show_ranged_attack_details(struct char_data *ch, struct char_data *victim,
                                      struct obj_data *weapon, bool combat_roll)
{
  struct obj_data *ammo = ranged_ammunition(ch);
  char details[2048];
  size_t used = 0;
  int enhancement, arrow_bonus, pbs, aim, range_penalty;

  if (!ammo)
    return;
  enhancement = MAX(GET_ENHANCEMENT_BONUS(ammo), weapon ? GET_ENHANCEMENT_BONUS(weapon) : 0);
  if (affected_by_spell(ch, SPELL_GREATER_MAGIC_WEAPON))
    enhancement = MAX(enhancement,
                      get_char_affect_modifier(ch, SPELL_GREATER_MAGIC_WEAPON, APPLY_SPECIAL));
  arrow_bonus = GET_OBJ_VAL(ammo, 0) == AMMO_TYPE_ARROW ? HAS_FEAT(ch, FEAT_ENHANCE_ARROW_MAGIC) : 0;
  pbs = point_blank_shot_bonus(ch, victim);
  aim = deadly_aim_step(ch);
  range_penalty = ranged_range_penalty(ch, victim, weapon);

  /* Combat gets only compact, shot-specific modifiers. The attacks command
   * retains names, stacking rules and passive feat explanations below. */
  if (combat_roll)
  {
    used += snprintf(details + used, sizeof(details) - used, " [Ammo:%+d", GET_ENHANCEMENT_BONUS(ammo));
    if (arrow_bonus)
      used += snprintf(details + used, sizeof(details) - used, " EA:%+d", arrow_bonus);
    if (pbs)
      used += snprintf(details + used, sizeof(details) - used, " PBS:+1");
    if (aim)
      used += snprintf(details + used, sizeof(details) - used, " DA:-%d/+%d", aim, aim * 2);
    if (range_penalty)
      used += snprintf(details + used, sizeof(details) - used, " Range:%+d", range_penalty);
    if (GET_OBJ_VAL(ammo, AMMO_VAL_DAMAGE_TYPE) > 0 &&
        GET_OBJ_VAL(ammo, AMMO_VAL_DAMAGE_TYPE) < NUM_DAM_TYPES &&
        GET_OBJ_VAL(ammo, AMMO_VAL_DAMAGE_DIE) > 0)
      used += snprintf(details + used, sizeof(details) - used, " +1d%d %s",
                       MIN(100, GET_OBJ_VAL(ammo, AMMO_VAL_DAMAGE_DIE)),
                       damtypes[GET_OBJ_VAL(ammo, AMMO_VAL_DAMAGE_TYPE)]);
    if (current_shot && current_shot->attacker == ch && current_shot->extra_projectile)
    {
      struct obj_data *extra = current_shot->extra_projectile;
      used += snprintf(details + used, sizeof(details) - used, " MS-ammo:%+d", GET_ENHANCEMENT_BONUS(extra));
      if (GET_OBJ_VAL(extra, AMMO_VAL_DAMAGE_TYPE) > 0 &&
          GET_OBJ_VAL(extra, AMMO_VAL_DAMAGE_TYPE) < NUM_DAM_TYPES &&
          GET_OBJ_VAL(extra, AMMO_VAL_DAMAGE_DIE) > 0)
        used += snprintf(details + used, sizeof(details) - used, " +1d%d %s",
                         MIN(100, GET_OBJ_VAL(extra, AMMO_VAL_DAMAGE_DIE)),
                         damtypes[GET_OBJ_VAL(extra, AMMO_VAL_DAMAGE_TYPE)]);
    }
    snprintf(details + used, sizeof(details) - used, "]");
    send_combat_roll_info(ch, "%s", details);
    return;
  }

  used += snprintf(details + used, sizeof(details) - used,
                   " [Ammo: %.120s; ammo enhancement %+d; weapon/ammo enhancement %+d (highest equipment/spell only)",
                   ammo->short_description ? ammo->short_description : "ammunition",
                   GET_ENHANCEMENT_BONUS(ammo), enhancement);
  if (arrow_bonus)
    used += snprintf(details + used, sizeof(details) - used,
                     "; Enhance Arrow %+d attack/damage (stacks with ammo)", arrow_bonus);
  if (pbs)
    used += snprintf(details + used, sizeof(details) - used,
                     "; Point Blank Shot +1 attack/damage");
  else if (HAS_FEAT(ch, FEAT_POINT_BLANK_SHOT) && !victim)
    used += snprintf(details + used, sizeof(details) - used,
                     "; Point Blank Shot +1 attack/damage within 30 ft (target required)");
  if (HAS_FEAT(ch, FEAT_PRECISE_SHOT) || HAS_FEAT(ch, FEAT_IMPROVED_PRECISE_SHOT))
    used += snprintf(details + used, sizeof(details) - used,
                     "; Precise Shot: no -4 firing-into-melee penalty");
  if (HAS_FEAT(ch, FEAT_IMPROVED_PRECISE_SHOT))
    used += snprintf(details + used, sizeof(details) - used,
                     "; Improved Precise Shot: ignores concealment below 50%%");
  if (aim)
    used += snprintf(details + used, sizeof(details) - used,
                     "; Deadly Aim -%d attack/%+d damage", aim, aim * 2);
  if (HAS_FEAT(ch, FEAT_RAPID_SHOT) && AFF_FLAGGED(ch, AFF_RAPID_SHOT))
    used += snprintf(details + used, sizeof(details) - used,
                     "; Rapid Shot mode: extra shot/-2 attack on eligible full attacks");
  if (HAS_FEAT(ch, FEAT_FAR_SHOT) && ranged_weapon_increment(ch, weapon) > 0)
    used += snprintf(details + used, sizeof(details) - used,
                     "; Far Shot: %d ft increments, -1 per extra increment",
                     ranged_weapon_increment(ch, weapon));
  if (range_penalty)
    used += snprintf(details + used, sizeof(details) - used,
                     "; range %+d attack", range_penalty);
  if (GET_OBJ_VAL(ammo, AMMO_VAL_DAMAGE_TYPE) > 0 &&
      GET_OBJ_VAL(ammo, AMMO_VAL_DAMAGE_TYPE) < NUM_DAM_TYPES &&
      GET_OBJ_VAL(ammo, AMMO_VAL_DAMAGE_DIE) > 0)
    used += snprintf(details + used, sizeof(details) - used,
                     "; ammo +1d%d %s damage", MIN(100, GET_OBJ_VAL(ammo, AMMO_VAL_DAMAGE_DIE)),
                     damtypes[GET_OBJ_VAL(ammo, AMMO_VAL_DAMAGE_TYPE)]);
  if (current_shot && current_shot->attacker == ch && current_shot->extra_projectile)
  {
    struct obj_data *extra = current_shot->extra_projectile;
    int extra_enhancement = MAX(GET_ENHANCEMENT_BONUS(extra), weapon ? GET_ENHANCEMENT_BONUS(weapon) : 0);
    if (affected_by_spell(ch, SPELL_GREATER_MAGIC_WEAPON))
      extra_enhancement = MAX(extra_enhancement,
                             get_char_affect_modifier(ch, SPELL_GREATER_MAGIC_WEAPON, APPLY_SPECIAL));
    used += snprintf(details + used, sizeof(details) - used,
                     "; Manyshot extra ammo: %.120s, enhancement %+d damage (highest only), "
                     "Enhance Arrow %+d damage (stacks with ammo); shares first roll",
                     extra->short_description ? extra->short_description : "ammunition",
                     extra_enhancement,
                     GET_OBJ_VAL(extra, 0) == AMMO_TYPE_ARROW ? HAS_FEAT(ch, FEAT_ENHANCE_ARROW_MAGIC) : 0);
    if (GET_OBJ_VAL(extra, AMMO_VAL_DAMAGE_TYPE) > 0 &&
        GET_OBJ_VAL(extra, AMMO_VAL_DAMAGE_TYPE) < NUM_DAM_TYPES &&
        GET_OBJ_VAL(extra, AMMO_VAL_DAMAGE_DIE) > 0)
      used += snprintf(details + used, sizeof(details) - used,
                       ", +1d%d %s damage", MIN(100, GET_OBJ_VAL(extra, AMMO_VAL_DAMAGE_DIE)),
                       damtypes[GET_OBJ_VAL(extra, AMMO_VAL_DAMAGE_TYPE)]);
  }
  snprintf(details + used, sizeof(details) - used, "]%s", combat_roll ? "" : "\r\n");
  if (combat_roll)
    send_combat_roll_info(ch, "%s", details);
  else
    send_to_char(ch, "%s", details);
}

int combat_melee_range(struct char_data *ch, struct obj_data *weapon)
{
  int type;
  if (IS_NPC(ch))
    return 5;
  if (weapon && GET_OBJ_TYPE(weapon) == ITEM_WEAPON)
  {
    type = ranged_weapon_melee_type(ch, weapon);
    if (!type)
      type = GET_OBJ_VAL(weapon, 0);
    if (type >= 0 && type < NUM_WEAPON_TYPES &&
        IS_SET(weapon_list[type].weaponFlags, WEAPON_FLAG_REACH))
      return 10;
  }
  return 5;
}

bool combat_attack_in_range(struct char_data *ch, struct char_data *victim, int attack_type,
                            struct obj_data *weapon)
{
  int distance = combat_distance(ch, victim);
  if (distance < 0)
    return FALSE;
  if (IS_NPC(ch) && !MOB_FLAGGED(ch, MOB_RANGED_ATTACK))
    return distance <= 5;
  if (IS_NPC(ch) && attack_type != ATTACK_TYPE_RANGED)
    return TRUE;
  if (attack_type == ATTACK_TYPE_RANGED)
  {
    if (weapon && GET_OBJ_TYPE(weapon) == ITEM_WEAPON)
    {
      int type = GET_OBJ_VAL(weapon, 0);
      if (type >= 0 && type < NUM_WEAPON_TYPES && weapon_list[type].range > 0)
        return (long)distance <=
               (long)ranged_weapon_increment(ch, weapon) * (is_throwing_weapon(ch, weapon) ? 5 : 10);
    }
    return TRUE;
  }
  if (attack_type == ATTACK_TYPE_PSIONICS || attack_type == ATTACK_TYPE_ELDRITCH_BLAST)
    return TRUE;
  if (attack_type == ATTACK_TYPE_UNARMED || attack_type >= ATTACK_TYPE_PRIMARY_EVO_BITE)
    weapon = NULL;
  return distance <= combat_melee_range(ch, weapon);
}

/* Movement changes only this opponent's separation, by at most one speed. */
/* A charge closes the gap as part of its full-round action. */
bool monster_charge_approach(struct char_data *ch, struct char_data *victim)
{
  struct combat_distance_data *entry;
  int distance, reach, speed;
  if (!ch || !victim || IN_ROOM(ch)==NOWHERE || IN_ROOM(ch)!=IN_ROOM(victim) ||
      AFF_FLAGGED(ch,AFF_GRAPPLED) || AFF_FLAGGED(ch,AFF_ENTANGLED) || legendary_grounded(ch))
    return FALSE;
  distance=combat_distance(ch,victim);
  reach=combat_melee_range(ch,get_wielded(ch,ATTACK_TYPE_PRIMARY));
  if (distance<0) return FALSE;
  if (distance<=reach) return TRUE;
  speed=MAX(0,get_speed(ch,FALSE));
  if (!speed || distance-reach>2*speed) return FALSE;
  start_combat_distance(ch,victim);
  entry=find_combat_distance(ch,victim);
  if (!entry) return FALSE;
  entry->distance=reach;
  return TRUE;
}

int advance_combat_distance(struct char_data *ch, struct char_data *victim, int desired)
{
  struct combat_distance_data *entry;
  int distance, speed, moved;
  bool measured;
  if (!ch || !victim || !is_action_available(ch, atMOVE, FALSE) || GET_POS(ch) < POS_FIGHTING ||
      AFF_FLAGGED(ch, AFF_STUN) || AFF_FLAGGED(ch, AFF_DAZED) || AFF_FLAGGED(ch, AFF_PARALYZED) ||
      char_has_mud_event(ch, eSTUNNED) || AFF_FLAGGED(ch, AFF_GRAPPLED) ||
      AFF_FLAGGED(ch, AFF_ENTANGLED) || legendary_grounded(ch))
    return 0;
  distance = combat_distance(ch, victim);
  if (distance < 0 || distance <= desired)
    return 0;
  measured = affected_by_spell(ch, SKILL_DEFENSIVE_STANCE) != 0;
  if (measured && (!class_feature_ready(ch) || CLASS_LEVEL(ch, CLASS_STALWART_DEFENDER) < 4 ||
      (CLASS_LEVEL(ch, CLASS_STALWART_DEFENDER) < 9 && CI_READY(ch, CI_ADVANCE) > time(NULL)) || GET_MOVE(ch) <= 0))
    return 0;
  speed = MAX(0, get_speed(ch, FALSE));
  if (measured) speed = MIN(speed, MIN(10, GET_MOVE(ch)));
  if (!speed)
    return 0;
  start_combat_distance(ch, victim);
  entry = find_combat_distance(ch, victim);
  if (!entry)
    return 0;
  entry->distance = MAX(desired, distance - speed);
  moved = distance - entry->distance;
  if (measured)
  {
    GET_MOVE(ch) -= moved;
    if (CLASS_LEVEL(ch, CLASS_STALWART_DEFENDER) < 9)
      CI_READY(ch, CI_ADVANCE) = time(NULL) + 3 * CI_ROUND_SECONDS;
  }
  USE_MOVE_ACTION(ch);
  return moved;
}

static void auto_advance_mob(struct char_data *ch, int phase)
{
  struct char_data *victim = FIGHTING(ch);
  int moved;
  if (!IS_NPC(ch) || phase != 1 || !victim)
    return;
  moved = advance_combat_distance(ch, victim, 5);
  if (moved)
  {
    act("$n advances toward $N.", FALSE, ch, NULL, victim, TO_NOTVICT);
    send_to_char(victim, "%s advances %d feet toward you (%d feet away).\r\n", PERS(ch, victim),
                 moved, combat_distance(ch, victim));
  }
}

/* head of l-list of fighting chars */
struct char_data *combat_list = NULL;

// external functions
void save_char_pets(struct char_data *ch);
bool is_using_keen_weapon(struct char_data *ch);
int hands_used(struct char_data *ch);

/* Weapon attack texts
 * don't forget to add to constants.c attack_hit_types */
struct attack_hit_type attack_hit_text[] = {
    {"hit", "hits"}, /* 0 */
    {"sting", "stings"},     {"whip", "whips"},         {"slash", "slashes"},
    {"bite", "bites"},       {"bludgeon", "bludgeons"}, /* 5 */
    {"crush", "crushes"},    {"pound", "pounds"},       {"claw", "claws"},
    {"maul", "mauls"},       {"thrash", "thrashes"}, /* 10 */
    {"pierce", "pierces"},   {"blast", "blasts"},       {"punch", "punches"},
    {"stab", "stabs"},       {"slice", "slices"}, /* 15 */
    {"thrust", "thrusts"},   {"hack", "hacks"},         {"rake", "rakes"},
    {"peck", "pecks"},       {"smash", "smashes"}, /* 20 */
    {"trample", "tramples"}, {"charge", "charges"},     {"gore", "gores"}};

/* currently unused */
#define NUM_ATTACK_DAMAGE_TYPE_TEXT 10
struct attack_hit_type attack_damage_type_text[NUM_ATTACK_DAMAGE_TYPE_TEXT] = {
    /* DAMAGE_TYPE_BLUDGEONING */
    {"bludgeon", "bludgeons"},
    {"pound", "pounds"},
    {"crush", "crushes"},

    /* DAMAGE_TYPE_SLASHING */
    {"slash", "slashes"},
    {"slice", "slices"},

    /* DAMAGE_TYPE_PIERCING */
    {"pierce", "pierces"},
    {"stab", "stabs"},

    /* unarmed, non-lethal */
    {"punch", "punches"},
    {"knee", "knees"},
    {"elbow", "elbows"},

};

static int natural_attack_roll_by_size(int attack_type, int size)
{
  switch (attack_type)
  {
  case ATTACK_TYPE_PRIMARY_EVO_BITE:
    switch (size)
    {
    case SIZE_FINE:
      return 1;
    case SIZE_DIMINUTIVE:
      return dice(1, 2);
    case SIZE_TINY:
      return dice(1, 3);
    case SIZE_SMALL:
      return dice(1, 4);
    case SIZE_LARGE:
      return dice(1, 8);
    case SIZE_HUGE:
      return dice(2, 6);
    case SIZE_GARGANTUAN:
      return dice(2, 8);
    case SIZE_COLOSSAL:
      return dice(4, 6);
    case SIZE_MEDIUM:
    default:
      return dice(1, 6);
    }

  case ATTACK_TYPE_PRIMARY_EVO_CLAWS:
    switch (size)
    {
    case SIZE_FINE:
      return 0;
    case SIZE_DIMINUTIVE:
      return 1;
    case SIZE_TINY:
      return dice(1, 2);
    case SIZE_SMALL:
      return dice(1, 3);
    case SIZE_LARGE:
      return dice(1, 6);
    case SIZE_HUGE:
      return dice(1, 8);
    case SIZE_GARGANTUAN:
      return dice(2, 6);
    case SIZE_COLOSSAL:
      return dice(2, 8);
    case SIZE_MEDIUM:
    default:
      return dice(1, 4);
    }

  case ATTACK_TYPE_PRIMARY_EVO_GORE:
    switch (size)
    {
    case SIZE_FINE:
      return 1;
    case SIZE_DIMINUTIVE:
      return dice(1, 2);
    case SIZE_TINY:
      return dice(1, 3);
    case SIZE_SMALL:
      return dice(1, 4);
    case SIZE_LARGE:
      return dice(1, 8);
    case SIZE_HUGE:
      return dice(2, 6);
    case SIZE_GARGANTUAN:
      return dice(2, 8);
    case SIZE_COLOSSAL:
      return dice(4, 6);
    case SIZE_MEDIUM:
    default:
      return dice(1, 6);
    }
  }

  return 0;
}

int natural_attack_damage_roll(struct char_data *ch, int attack_type)
{
  int draconic_level;

  if (!ch)
    return 0;

  if (attack_type == ATTACK_TYPE_PRIMARY_EVO_CLAWS && HAS_FEAT(ch, FEAT_CLAWS_AND_BITE))
  {
    draconic_level = get_effective_draconic_bloodline_level(ch);
    return dice(1, draconic_level >= 7 ? 6 : 4);
  }

  return natural_attack_roll_by_size(attack_type, GET_SIZE(ch));
}

int natural_attack_w_type(int attack_type)
{
  switch (attack_type)
  {
  case ATTACK_TYPE_PRIMARY_EVO_BITE:
    return TYPE_BITE;
  case ATTACK_TYPE_PRIMARY_EVO_CLAWS:
    return TYPE_CLAW;
  case ATTACK_TYPE_PRIMARY_EVO_GORE:
    return TYPE_GORE;
  }

  return TYPE_HIT;
}

int natural_attack_damage_type(int attack_type)
{
  switch (attack_type)
  {
  case ATTACK_TYPE_PRIMARY_EVO_CLAWS:
    return DAM_SLICE;
  case ATTACK_TYPE_PRIMARY_EVO_BITE:
  case ATTACK_TYPE_PRIMARY_EVO_GORE:
    return DAM_PUNCTURE;
  }

  return DAM_BLUDGEON;
}

int natural_attack_strength_bonus(struct char_data *ch, int total_natural_attacks, bool secondary)
{
  int str_bonus = 0;

  if (!ch)
    return 0;

  str_bonus = GET_STR_BONUS(ch);
  if (secondary)
    return str_bonus / 2;

  if (total_natural_attacks <= 1)
    return str_bonus * 3 / 2;

  return str_bonus;
}

static bool has_feral_combat_training_for_attack(struct char_data *ch, int attack_type)
{
  if (!ch || IS_NPC(ch))
    return FALSE;

  switch (attack_type)
  {
  case ATTACK_TYPE_PRIMARY_EVO_BITE:
    return HAS_COMBAT_FEAT(ch, CFEAT_FERAL_COMBAT_TRAINING, WEAPON_FAMILY_NATURAL_BITE);
  case ATTACK_TYPE_PRIMARY_EVO_CLAWS:
    return HAS_COMBAT_FEAT(ch, CFEAT_FERAL_COMBAT_TRAINING, WEAPON_FAMILY_NATURAL_CLAW);
  }

  return FALSE;
}

static bool epic_natural_avoidance(struct char_data *,struct char_data *,int,int,int);

void monster_distraction_damage(struct char_data *ch, struct char_data *victim)
{
  struct affected_type af;
  if (!ch || !victim || ch == victim || !IS_NPC(ch) || ch->monster_distraction_dc < 1 ||
      !IS_LIVING(victim) || affected_by_spell(victim, AFFECT_MONSTER_DISTRACTION) ||
      savingthrow_destiny(ch, victim, SAVING_FORT, ch->monster_distraction_dc, 0)) return;
  new_affect(&af); af.spell = AFFECT_MONSTER_DISTRACTION; af.duration = -1;
  af.legendary_expiry = legendary_effects_now() + 6;
  SET_BIT_AR(af.bitvector, AFF_NAUSEATED);
  affect_to_char(victim, &af);
  send_to_char(victim, "You are overwhelmed by nausea!\r\n");
}

void monster_entrap_hit(struct char_data *ch, struct char_data *victim)
{
  struct affected_type af, *old;
  if (!ch || !victim || !IS_NPC(ch) || !ch->monster_restriction[1].chance ||
      AFF_FLAGGED(victim,AFF_FREE_MOVEMENT) ||
      rand_number(1,100)>ch->monster_restriction[1].chance ||
      savingthrow_destiny(ch,victim,SAVING_FORT,ch->monster_restriction[1].dc,0)) return;
  for (old=victim->affected; old && old->spell!=AFFECT_MONSTER_ENTRAP; old=old->next) {}
  if (old && old->modifier>=2) return;
  new_affect(&af); af.spell=AFFECT_MONSTER_ENTRAP; af.modifier=old ? 2 : 1;
  af.duration=ch->monster_restriction[1].duration*10;
  af.epic_save_dc=ch->monster_restriction[1].dc;
  af.epic_cl=old ? old->epic_cl : MAX(1,ch->monster_entrap_hp ? ch->monster_entrap_hp : 10);
  af.epic_save_type=old ? old->epic_save_type : ch->monster_entrap_hardness;
  SET_BIT_AR(af.bitvector,AFF_ENTANGLED);
  if (old) affect_remove(victim,old);
  affect_to_char(victim,&af);
  send_to_char(victim,af.modifier==2 ? "The binding hardens, leaving you helpless!\r\n" :
                                      "You are trapped in a binding! Use struggle to break free.\r\n");
}

static void monster_contain(struct char_data *ch, struct char_data *victim, int kind)
{
  struct affected_type af;
  if (affected_by_spell(victim,AFFECT_MONSTER_CONTAINED)) return;
  new_affect(&af); af.spell=AFFECT_MONSTER_CONTAINED; af.duration=-1;
  af.specific=kind; af.epic_source=GET_ID(ch);
  SET_BIT_AR(af.bitvector,AFF_ENTANGLED);
  if (kind==1) SET_BIT_AR(af.bitvector,AFF_PINNED);
  else SET_BIT_AR(af.bitvector,AFF_GRAPPLED);
  affect_to_char(victim,&af);
  act(kind==1 ? "$n engulfs you! Use struggle to escape." : "$n swallows you whole! Use struggle to escape.",
      FALSE,ch,NULL,victim,TO_VICT);
}

bool monster_swallow_attempt(struct char_data *ch, bool fast)
{
  struct char_data *victim;
  if (!ch || !IS_NPC(ch) || !ch->monster_restriction[3].chance ||
      (fast && !ch->monster_restriction[2].chance) || !(victim=GRAPPLE_TARGET(ch)) ||
      GRAPPLE_ATTACKER(victim)!=ch || IN_ROOM(ch)!=IN_ROOM(victim) ||
      GET_SIZE(victim)>=GET_SIZE(ch) || affected_by_spell(victim,AFFECT_MONSTER_CONTAINED) ||
      rand_number(1,100)>ch->monster_restriction[3].chance ||
      (fast && rand_number(1,100)>ch->monster_restriction[2].chance)) return FALSE;
  if (ch->char_specials.monster_swallow_wound_heal_target>0)
  {
    if (GET_HIT(ch)<ch->char_specials.monster_swallow_wound_heal_target) return FALSE;
    ch->char_specials.monster_swallow_wound_heal_target=0;
  }
  if (!fast && !is_action_available(ch,atSTANDARD,FALSE)) return FALSE;
  if (!fast) USE_STANDARD_ACTION(ch);
  if (combat_maneuver_check(ch,victim,COMBAT_MANEUVER_TYPE_PIN,0)<=0) return TRUE;
  {
    long victim_id=GET_ID(victim), source_id=GET_ID(ch);
    int bite_count=1, bite_sides=1;
    compute_barehand_dam_dice(ch,&bite_count,&bite_sides);
    if (damage(ch,victim,dice(MAX(1,bite_count),MAX(1,bite_sides)),TYPE_UNDEFINED,DAM_PUNCTURE,FALSE)<0 ||
        find_char(source_id)!=ch || find_char(victim_id)!=victim || IN_ROOM(ch)!=IN_ROOM(victim)) return TRUE;
  }
  clear_grapple(victim,ch);
  monster_contain(ch,victim,2);
  return TRUE;
}

bool monster_engulf_round(struct char_data *ch)
{
  struct char_data *target,*victim;
  struct monster_area_context area;
  size_t i;
  long source_id;
  if (!ch || !IS_NPC(ch) || !ch->monster_restriction[0].chance || !(target=FIGHTING(ch)) ||
      IN_ROOM(ch)==NOWHERE || IN_ROOM(ch)!=IN_ROOM(target) ||
      !is_action_available(ch,atSTANDARD,FALSE) || !is_action_available(ch,atMOVE,FALSE) ||
      rand_number(1,100)>ch->monster_restriction[0].chance ||
      !monster_area_begin(ch,target,AFFECT_MONSTER_CONTAINED,&area)) return FALSE;
  USE_FULL_ROUND_ACTION(ch);
  source_id=GET_ID(ch);
  for (i=0;i<area.count;i++)
  {
    bool attacked=FALSE;
    victim=find_char(area.target_ids[i]);
    if (!victim || victim==ch || IN_ROOM(victim)!=IN_ROOM(ch) ||
        !aoeOK(ch,victim,AFFECT_MONSTER_CONTAINED) ||
        affected_by_spell(victim,AFFECT_MONSTER_CONTAINED) || AFF_FLAGGED(victim,AFF_FREE_MOVEMENT)) continue;
    if (victim->char_specials.monster_engulf_counterattack && AWAKE(victim) &&
        !AFF_FLAGGED(victim,AFF_STUN) && !AFF_FLAGGED(victim,AFF_PARALYZED) && !AFF_FLAGGED(victim,AFF_DAZED))
    {
      int before=GET_TOTAL_AOO(victim);
      long victim_id=GET_ID(victim);
      attack_of_opportunity(victim,ch,0);
      if (find_char(source_id)!=ch || DEAD(ch) || MOB_FLAGGED(ch,MOB_NOTDEADYET)) break;
      if (find_char(victim_id)!=victim || DEAD(victim) || IN_ROOM(victim)!=IN_ROOM(ch)) continue;
      attacked=GET_TOTAL_AOO(victim)>before;
    }
    if (!attacked && savingthrow_destiny(ch,victim,SAVING_REFL,ch->monster_restriction[0].dc,0)) continue;
    monster_contain(ch,victim,1);
  }
  monster_area_end(find_char(source_id)==ch ? ch : NULL,&area);
  return TRUE;
}

bool monster_energy_drain_hit(struct char_data *ch, struct char_data *victim, bool critical)
{
  struct affected_type af;
  int n, levels;
  if (!ch || !victim || !IS_NPC(ch) || !IS_LIVING(victim) ||
      AFF_FLAGGED(victim,AFF_DEATH_WARD) || ch->monster_energy_drain.levels < 1 ||
      ch->monster_energy_drain.dc < 1) return FALSE;
  levels=MIN(40,ch->monster_energy_drain.levels*(critical ? 2 : 1));
  for (n=0; n<levels; n++)
  {
    new_affect(&af); af.spell=AFFECT_MONSTER_ENERGY_DRAIN; af.location=APPLY_HIT;
    af.modifier=-5; af.bonus_type=BONUS_TYPE_UNDEFINED; af.duration=-1;
    af.epic_save_dc=ch->monster_energy_drain.dc;
    af.epic_cast_serial=(int64_t)time(NULL)+SECS_PER_REAL_DAY;
    affect_to_char(victim,&af);
  }
  if (!IS_NPC(victim)) calculate_max_hp(victim,FALSE);
  GET_HIT(victim)=MIN(GET_HIT(victim)-5*levels,GET_MAX_HIT(victim));
  if (ch->char_specials.monster_drain_temp_expiry <= time(NULL))
    ch->char_specials.monster_drain_temp_hp=0;
  ch->char_specials.monster_drain_temp_hp+=5*levels;
  ch->char_specials.monster_drain_temp_expiry=time(NULL)+SECS_PER_REAL_HOUR;
  send_to_char(victim,"Your life force is drained by %d negative level%s!\r\n",levels,levels==1?"":"s");
  if (get_char_affect_modifier(victim,AFFECT_LEVEL_DRAIN,APPLY_SPECIAL)>=GET_LEVEL(victim))
  { die(victim,ch); return TRUE; }
  update_pos(victim);
  if (GET_POS(victim)==POS_DEAD) { die(victim,ch); return TRUE; }
  return FALSE;
}

bool monster_jet_round(struct char_data *ch)
{
  struct char_data *target; struct combat_distance_data *entry; int distance;
  if (!ch || !IS_NPC(ch) || !ch->monster_anatomy[9] || !(target=FIGHTING(ch)) ||
      IN_ROOM(ch)==NOWHERE || SECT(IN_ROOM(ch))!=SECT_UNDERWATER ||
      IN_ROOM(ch)!=IN_ROOM(target) || GET_HIT(ch)>GET_MAX_HIT(ch)/2 ||
      ch->char_specials.monster_jet_ready>time(NULL) || AFF_FLAGGED(ch,AFF_GRAPPLED) ||
      AFF_FLAGGED(ch,AFF_ENTANGLED) || legendary_grounded(ch) ||
      !is_action_available(ch,atMOVE,FALSE) || !is_action_available(ch,atSTANDARD,FALSE)) return FALSE;
  distance=combat_distance(ch,target);
  if (distance<0 || distance>=ROOM_SIZE(IN_ROOM(ch))) return FALSE;
  start_combat_distance(ch,target); entry=find_combat_distance(ch,target); if (!entry) return FALSE;
  entry->distance=MIN(ROOM_SIZE(IN_ROOM(ch)),distance+ch->monster_anatomy[9]);
  ch->char_specials.monster_jet_ready=time(NULL)+30; USE_MOVE_ACTION(ch); USE_STANDARD_ACTION(ch);
  act("$n jets backward through the water!",FALSE,ch,NULL,target,TO_ROOM); return TRUE;
}

void monster_stench_round(struct char_data *ch)
{
  struct char_data *victim, *next;
  struct affected_type af, *old;
  if (!ch || !IS_NPC(ch) || !ch->monster_senses[20] || IN_ROOM(ch)==NOWHERE) return;
  for (victim=world[IN_ROOM(ch)].people;victim;victim=next) {
    next=victim->next_in_room;
    if (victim==ch || !IS_LIVING(victim) || monster_no_breath(victim) || combat_distance(ch,victim)>30 ||
        !aoeOK(ch,victim,AFFECT_MONSTER_STENCH)) continue;
    for (old=victim->affected;old;old=old->next)
      if (old->spell==AFFECT_MONSTER_STENCH_IMMUNITY && old->epic_source==GET_ID(ch)) break;
    if (old) continue;
    new_affect(&af); af.spell=AFFECT_MONSTER_STENCH_IMMUNITY; af.duration=SECS_PER_REAL_DAY/6;
    af.epic_source=GET_ID(ch); affect_to_char(victim,&af);
    if (savingthrow_destiny(ch,victim,SAVING_FORT,ch->monster_senses[20],AFFECT_MONSTER_STENCH)) continue;
    new_affect(&af); af.spell=AFFECT_MONSTER_STENCH; af.duration=10;
    SET_BIT_AR(af.bitvector,AFF_SICKENED); affect_to_char(victim,&af);
    send_to_char(victim,"The foul stench makes you sick!\r\n");
  }
}

/* A creature is exposed only once per source per real day, even on a save. */
void monster_frightful_presence(struct char_data *ch)
{
  struct char_data *target, *victim;
  struct affected_type af, *old;
  struct monster_area_context area;
  size_t i;
  long source_id;
  if (!ch || !IS_NPC(ch) || !ch->monster_senses[8] || !(target=FIGHTING(ch)) ||
      IN_ROOM(ch)==NOWHERE || IN_ROOM(ch)!=IN_ROOM(target) ||
      !monster_area_begin(ch,target,SPELL_FEAR,&area)) return;
  source_id=GET_ID(ch);
  for (i=0;i<area.count;i++) {
    victim=find_char(area.target_ids[i]);
    if (!victim || IN_ROOM(victim)!=IN_ROOM(ch) || victim==ch ||
        GET_LEVEL(victim)>=GET_LEVEL(ch) || combat_distance(ch,victim)>30 ||
        !aoeOK(ch,victim,SPELL_FEAR) || is_immune_fear(ch,victim,FALSE) ||
        is_immune_mind_affecting(ch,victim,FALSE)) continue;
    for (old=victim->affected;old;old=old->next)
      if (old->spell==AFFECT_MONSTER_FRIGHTFUL_IMMUNITY && old->epic_source==source_id) break;
    if (old) continue;
    new_affect(&af); af.spell=AFFECT_MONSTER_FRIGHTFUL_IMMUNITY;
    af.duration=SECS_PER_REAL_DAY/6; af.epic_source=source_id; affect_to_char(victim,&af);
    if (savingthrow_destiny(ch,victim,SAVING_WILL,ch->monster_senses[8],SPELL_FEAR)) continue;
    new_affect(&af); af.spell=AFFECT_MONSTER_FRIGHTFUL_SHAKEN; af.duration=dice(5,6);
    SET_BIT_AR(af.bitvector,AFF_SHAKEN); affect_to_char(victim,&af);
    send_to_char(victim,"A terrifying presence leaves you shaken!\r\n");
  }
  monster_area_end(find_char(source_id)==ch ? ch : NULL,&area);
}

bool monster_fear_round(struct char_data *ch, int which)
{
  struct char_data *victim, *target;
  struct affected_type af;
  struct monster_area_context area;
  size_t i;
  long source_id;
  int count;
  if (!ch || !IS_NPC(ch) || which < 0 || which > 1 ||
      !ch->monster_fear[which].type || !ch->monster_fear[which].chance ||
      !ch->monster_fear[which].dc || !ch->monster_fear[which].duration ||
      !ch->monster_fear[which].recharge || !(target=FIGHTING(ch)) ||
      IN_ROOM(ch)==NOWHERE || IN_ROOM(ch)!=IN_ROOM(target) ||
      ch->char_specials.monster_fear_ready[which]>time(NULL) ||
      (which == 1 && !is_action_available(ch, atSTANDARD, FALSE)) ||
      rand_number(1,100)>ch->monster_fear[which].chance) return FALSE;
  if (!monster_area_begin(ch,target,SPELL_FEAR,&area)) return FALSE;
  source_id=GET_ID(ch);
  ch->char_specials.monster_fear_ready[which]=time(NULL)+6*ch->monster_fear[which].recharge;
  if (which == 1) USE_STANDARD_ACTION(ch);
  count=(which == 1 && ch->monster_fear[which].type == 2) ? 1 : (int)area.count;
  for (i=0; i<(size_t)count; i++)
  {
    victim = which == 1 && ch->monster_fear[which].type == 2 ? target : find_char(area.target_ids[i]);
    if (!victim || IN_ROOM(victim)!=IN_ROOM(ch) || victim==ch || !aoeOK(ch,victim,SPELL_FEAR) ||
        is_immune_fear(ch,victim,FALSE) || is_immune_mind_affecting(ch,victim,FALSE) ||
        savingthrow_destiny(ch,victim,SAVING_WILL,ch->monster_fear[which].dc,SPELL_FEAR)) continue;
    if (affected_by_spell(victim,SPELL_FEAR)) continue;
    new_affect(&af); af.spell=SPELL_FEAR; af.duration=ch->monster_fear[which].duration;
    SET_BIT_AR(af.bitvector,AFF_FEAR); affect_to_char(victim,&af);
    send_to_char(victim,"A wave of supernatural fear overwhelms you!\r\n");
  }
  monster_area_end(find_char(source_id)==ch ? ch : NULL,&area);
  return TRUE;
}

/* A gaze affects the creature's current enemy when it can see the monster. */
void monster_gaze_round(struct char_data *ch)
{
  struct char_data *victim;
  struct affected_type af;
  if (!ch || !IS_NPC(ch) || !ch->monster_gaze.chance || !(victim=FIGHTING(ch)) ||
      IN_ROOM(ch)==NOWHERE || IN_ROOM(ch)!=IN_ROOM(victim) || !AWAKE(victim) ||
      affected_by_spell(victim,AFFECT_BLINDFOLD) || !CAN_SEE(victim,ch) || affected_by_spell(victim,SPELL_FEAR) ||
      is_immune_fear(ch,victim,FALSE) || is_immune_mind_affecting(ch,victim,FALSE) ||
      rand_number(1,100)>ch->monster_gaze.chance ||
      savingthrow_destiny(ch,victim,SAVING_WILL,ch->monster_gaze.dc,SPELL_FEAR)) return;
  new_affect(&af); af.spell=SPELL_FEAR; af.duration=ch->monster_gaze.duration;
  SET_BIT_AR(af.bitvector,AFF_FEAR); affect_to_char(victim,&af);
  act("$n's terrible gaze fills you with fear!", FALSE, ch, NULL, victim, TO_VICT);
}

/* Builder-configured on-hit ability damage; one saved affect per score and type. */
void monster_ability_damage_hit(struct char_data *ch, struct char_data *victim)
{
  static const int locations[] = { APPLY_NONE, APPLY_STR, APPLY_DEX, APPLY_CON, APPLY_INT, APPLY_WIS, APPLY_CHA };
  static const char *names[] = { "", "strength", "dexterity", "constitution", "intelligence", "wisdom", "charisma" };
  int scores[7], ability, spell, amount;
  struct affected_type af, *old;
  if (!ch || !victim || !IS_NPC(ch)) return;
  ability = ch->monster_ability_damage.ability;
  if (ability < 1 || ability > 6 || ch->monster_ability_damage.chance < 1 ||
      ch->monster_ability_damage.die < 1 || ch->monster_ability_damage.dc < 1 ||
      ch->monster_ability_damage.save < 0 || ch->monster_ability_damage.save > 4 ||
      HAS_REAL_FEAT(victim, FEAT_ESSENCE_OF_UNDEATH)) return;
  if (rand_number(1, 100) > ch->monster_ability_damage.chance ||
      savingthrow_destiny(ch, victim, ch->monster_ability_damage.save,
                          ch->monster_ability_damage.dc, 0)) return;
  scores[1] = GET_STR(victim); scores[2] = GET_DEX(victim); scores[3] = GET_CON(victim);
  scores[4] = GET_INT(victim); scores[5] = GET_WIS(victim); scores[6] = GET_CHA(victim);
  amount = MIN(dice(1, MIN(100, ch->monster_ability_damage.die)), MAX(0, scores[ability] - 1));
  if (!amount) return;
  spell = ch->monster_ability_damage.drain ? AFFECT_MONSTER_ABILITY_DRAIN : AFFECT_MONSTER_ABILITY_DAMAGE;
  new_affect(&af);
  af.spell = spell; af.location = locations[ability]; af.modifier = -amount;
  af.bonus_type = BONUS_TYPE_UNDEFINED;
  af.duration = spell == AFFECT_MONSTER_ABILITY_DRAIN ? -1 : SECS_PER_MUD_DAY / 6;
  for (old = victim->affected; old; old = old->next)
    if (old->spell == spell && old->location == af.location)
    {
      af.modifier += old->modifier;
      af.duration = old->duration;
      affect_remove(victim, old);
      break;
    }
  affect_to_char(victim, &af);
  send_to_char(victim, "Your %s suffers %d point%s of ability %s!\r\n", names[ability], amount,
               amount == 1 ? "" : "s", ch->monster_ability_damage.drain ? "drain" : "damage");
}

void monster_attach_hit(struct char_data *ch, struct char_data *victim)
{
  if (ch && IS_NPC(ch) && ch->monster_attach_chance > 0 &&
      rand_number(1, 100) <= ch->monster_attach_chance)
    monster_attach(ch, victim);
}

/* Constitution damage from blood drain shares natural healing with other damage. */
void monster_blood_drain_tick(struct char_data *ch)
{
  struct char_data *victim;
  struct affected_type af, *old;
  int amount;
  if (!ch || !IS_NPC(ch) || ch->monster_blood_drain.dice < 1 ||
      ch->monster_blood_drain.sides < 1 || !(victim = GRAPPLE_TARGET(ch)) ||
      GRAPPLE_ATTACKER(victim) != ch || IN_ROOM(ch) == NOWHERE || IN_ROOM(ch) != IN_ROOM(victim) ||
      GET_POS(ch) <= POS_DEAD || GET_POS(victim) <= POS_DEAD || !IS_LIVING(victim) || IS_OOZE(victim) || IS_ELEMENTAL(victim) ||
      HAS_REAL_FEAT(victim, FEAT_ESSENCE_OF_UNDEATH)) return;
  amount = MIN(dice(1, MIN(100, ch->monster_blood_drain.sides)),
               MAX(0, GET_CON(victim) - 1));
  if (!amount) return;
  new_affect(&af);
  af.spell = AFFECT_MONSTER_ABILITY_DAMAGE; af.location = APPLY_CON; af.modifier = -amount;
  af.duration = SECS_PER_MUD_DAY / 6; af.bonus_type = BONUS_TYPE_UNDEFINED;
  for (old = victim->affected; old; old = old->next)
    if (old->spell == af.spell && old->location == af.location)
    {
      af.modifier += old->modifier; af.duration = old->duration;
      affect_remove(victim, old);
      break;
    }
  affect_to_char(victim, &af);
  send_to_char(victim, "Your blood is drained, costing you %d Constitution!\r\n", amount);
}

/* Blood rage is queued by actual damage and begins on the next combat round. */
void monster_blood_rage_round(struct char_data *ch)
{
  struct affected_type af;
  int locations[] = { APPLY_STR, APPLY_CON, APPLY_AC_NEW };
  int n;
  if (!ch || !IS_NPC(ch) || !ch->monster_blood_rage || !ch->char_specials.monster_rage_pending ||
      !FIGHTING(ch) || affected_by_spell(ch, AFFECT_MONSTER_BLOOD_RAGE)) return;
  ch->char_specials.monster_rage_pending = 0;
  for (n = 0; n < 3; n++)
  {
    new_affect(&af); af.spell = AFFECT_MONSTER_BLOOD_RAGE; af.duration = 10;
    af.location = locations[n]; af.modifier = n == 2 ? -2 : 2;
    af.bonus_type = BONUS_TYPE_UNDEFINED;
    affect_to_char(ch, &af);
  }
  act("$n erupts into a blood rage!", FALSE, ch, NULL, NULL, TO_ROOM);
}

/* Use the existing NPC area breath spells and their normal targeting rules. */
bool monster_breath_round(struct char_data *ch)
{
  static const int breaths[] = { 0, SPELL_FIRE_BREATHE, SPELL_FROST_BREATHE,
                                  SPELL_LIGHTNING_BREATHE, SPELL_ACID_BREATHE, SPELL_GAS_BREATHE };
  int type;
  if (!ch || !IS_NPC(ch) || !(type = ch->monster_breath.type) || type > 5 || type < 1 ||
      !FIGHTING(ch) || IN_ROOM(ch) == NOWHERE || IN_ROOM(ch) != IN_ROOM(FIGHTING(ch)) ||
      MOB_FLAGGED(ch, MOB_NO_AI) || !AWAKE(ch) || IS_CASTING(ch) ||
      AFF_FLAGGED(ch, AFF_STUN) || AFF_FLAGGED(ch, AFF_PARALYZED) || AFF_FLAGGED(ch, AFF_DAZED) ||
      AFF_FLAGGED(ch, AFF_NAUSEATED) || char_has_mud_event(ch, eSTUNNED) ||
      !is_action_available(ch, atSTANDARD, FALSE) || ch->monster_breath.chance <= 0 ||
      ch->monster_breath.recharge <= 0 || ch->char_specials.monster_breath_ready > time(NULL) ||
      rand_number(1, 100) > ch->monster_breath.chance) return FALSE;
  {
    long source_id = GET_ID(ch);
    struct monster_area_context area;
    if (!monster_area_begin(ch, FIGHTING(ch), breaths[type], &area)) return FALSE;
    ch->char_specials.monster_breath_ready = time(NULL) + ch->monster_breath.recharge * 6;
    USE_STANDARD_ACTION(ch);
    call_magic(ch, NULL, NULL, breaths[type], 0, GET_LEVEL(ch), CAST_WEAPON_SPELL);
    monster_area_end(find_char(source_id) == ch ? ch : NULL, &area);
  }
  return TRUE;
}

int monster_constrict(struct char_data *ch, struct char_data *victim)
{
  if (!ch || !victim || !IS_NPC(ch) || ch->monster_constrict_die < 1 ||
      ch->monster_constrict_die > 100) return 0;
  act("$n constricts $N!", FALSE, ch, NULL, victim, TO_NOTVICT);
  act("$n constricts you!", FALSE, ch, NULL, victim, TO_VICT);
  return damage(ch, victim, dice(1, ch->monster_constrict_die), TYPE_UNDEFINED, DAM_BLUDGEON, FALSE);
}

void monster_curse_hit(struct char_data *ch, struct char_data *victim)
{
  struct affected_type af;
  int i, locations[] = { APPLY_HITROLL, APPLY_DAMROLL, APPLY_SAVING_WILL };
  if (!ch || !victim || !IS_NPC(ch) || ch->monster_curse.chance < 1 ||
      ch->monster_curse.chance > 100 || ch->monster_curse.dc < 1 || ch->monster_curse.dc > 100 ||
      affected_by_spell(victim, SPELL_CURSE) || rand_number(1,100) > ch->monster_curse.chance ||
      savingthrow_destiny(ch, victim, SAVING_WILL, ch->monster_curse.dc, 0)) return;
  for (i = 0; i < 3; i++)
  {
    new_affect(&af); af.spell = SPELL_CURSE; af.duration = -1;
    af.location = locations[i]; af.modifier = -2; af.bonus_type = BONUS_TYPE_UNDEFINED;
    SET_BIT_AR(af.bitvector, AFF_CURSE); affect_to_char(victim, &af);
  }
  send_to_char(victim, "A curse settles upon you!\r\n");
}

/* Burn is a separate damage packet, so it does not recursively count as a hit. */
int monster_burn_hit(struct char_data *ch, struct char_data *victim)
{
  struct affected_type af;
  int die, dc, result, saved;
  long victim_id;
  if (!ch || !victim || !IS_NPC(ch) || !(die = ch->monster_burn.die) ||
      die < 1 || die > 100 || (dc = ch->monster_burn.dc) < 1 || dc > 100) return 0;
  saved = savingthrow_destiny(ch, victim, SAVING_REFL, dc, 0);
  victim_id = GET_ID(victim);
  result = damage(ch, victim, dice(1, die), TYPE_UNDEFINED, DAM_FIRE, FALSE);
  if (result > 0 && !saved && find_char(victim_id) == victim &&
      !affected_by_spell(victim, AFFECT_MONSTER_BURN))
  {
    new_affect(&af); af.spell = AFFECT_MONSTER_BURN; af.duration = dice(1, 4);
    af.modifier = die; af.epic_save_dc = dc; af.bonus_type = BONUS_TYPE_UNDEFINED;
    affect_to_char(victim, &af);
    send_to_char(victim, "Flames cling to you!\r\n");
  }
  return result;
}

/* Bleeds do not stack: retain the stronger average damage. */
void monster_bleed_hit(struct char_data *ch, struct char_data *victim)
{
  struct affected_type af, *old;
  if (!ch || !victim || !IS_NPC(ch) || ch->monster_bleed.chance < 1 ||
      ch->monster_bleed.dice < 1 || ch->monster_bleed.sides < 1 ||
      !IS_LIVING(victim) || rand_number(1, 100) > ch->monster_bleed.chance) return;
  for (old = victim->affected; old; old = old->next)
    if (old->spell == AFFECT_MONSTER_BLEED)
    {
      if (old->modifier * (old->specific + 1) >=
          (ch->monster_bleed.sides + 1)) return;
      affect_remove(victim, old);
      break;
    }
  new_affect(&af);
  af.spell = AFFECT_MONSTER_BLEED; af.duration = -1; af.bonus_type = BONUS_TYPE_UNDEFINED;
  af.modifier = 1; af.specific = ch->monster_bleed.sides;
  SET_BIT_AR(af.bitvector, AFF_BLEED);
  affect_to_char(victim, &af);
  send_to_char(victim, "Your wounds begin to bleed!\r\n");
}

static void monster_apply_poison(struct char_data *ch, struct char_data *victim,
                                 int type, int chance, int save, int dc)
{
  int poison;
  if (!ch || !victim || !IS_NPC(ch) || type<1 || type>POISON_TYPE_END-POISON_TYPE_START+1 ||
      chance<1 || chance>100 || save<0 || save>4 || dc<1 || dc>100 ||
      !can_poison(victim) || HAS_FEAT(victim,FEAT_POISON_IMMUNITY) ||
      HAS_FEAT(victim,FEAT_SOUL_OF_THE_FEY) || rand_number(1,100)>chance) return;
  poison=POISON_TYPE_START+type-1;
  if (savingthrow_destiny(ch,victim,save,dc,poison)) return;
  mag_affects(GET_LEVEL(ch),ch,victim,NULL,poison,save,CAST_MONSTER_POISON,0);
}
void monster_poison_hit(struct char_data *ch, struct char_data *victim)
{
  if (!ch) return;
  monster_apply_poison(ch,victim,ch->monster_poison.type,ch->monster_poison.chance,
                       ch->monster_poison.save,ch->monster_poison.dc);
}

/* Triggering the effect consumes its recharge even when the save succeeds. */
void monster_paralysis_hit(struct char_data *ch, struct char_data *victim)
{
  struct affected_type af;
  if (!ch || !victim || !IS_NPC(ch) || ch->monster_paralysis.chance<1 ||
      ch->monster_paralysis.chance>100 || ch->monster_paralysis.dc<1 || ch->monster_paralysis.dc>100 ||
      ch->monster_paralysis.duration<1 || ch->monster_paralysis.duration>100 ||
      ch->monster_paralysis.recharge<1 || ch->monster_paralysis.recharge>100 ||
      ch->char_specials.monster_paralysis_ready>time(NULL) || paralysis_immunity(victim) ||
      AFF_FLAGGED(victim,AFF_PARALYZED) || rand_number(1,100)>ch->monster_paralysis.chance) return;
  ch->char_specials.monster_paralysis_ready=time(NULL)+6*ch->monster_paralysis.recharge;
  if (savingthrow_destiny(ch,victim,SAVING_FORT,ch->monster_paralysis.dc,0)) return;
  new_affect(&af); af.spell=AFFECT_MONSTER_PARALYSIS; af.duration=ch->monster_paralysis.duration;
  SET_BIT_AR(af.bitvector,AFF_PARALYZED); affect_to_char(victim,&af);
  send_to_char(victim,"Your muscles lock up in paralysis!\r\n");
}

/* Permanent petrification is its own affect, so ordinary paralysis and
 * blindness cures do not remove it. */
static void monster_petrify_target(struct char_data *ch, struct char_data *victim)
{
  struct affected_type af; struct char_data *person, *next;
  if (!ch || !victim || ch==victim || AFF_FLAGGED(victim,AFF_PETRIFIED) ||
      rand_number(1,100)>ch->monster_petrify.chance ||
      savingthrow_destiny(ch,victim,ch->monster_petrify.save,ch->monster_petrify.dc,0)) return;
  new_affect(&af); af.spell=AFFECT_MONSTER_PETRIFIED; af.duration=-1;
  SET_BIT_AR(af.bitvector,AFF_PETRIFIED); affect_to_char(victim,&af);
  resetCastingData(victim);
  if (GET_QUEUE(victim)) clear_action_queue(GET_QUEUE(victim));
  if (GET_ATTACK_QUEUE(victim)) clear_attack_queue(GET_ATTACK_QUEUE(victim));
  if (GRAPPLE_TARGET(victim)) clear_grapple(victim,GRAPPLE_TARGET(victim));
  else if (GRAPPLE_ATTACKER(victim)) clear_grapple(GRAPPLE_ATTACKER(victim),victim);
  if (FIGHTING(victim)) stop_fighting(victim);
  if (IN_ROOM(victim)!=NOWHERE) for (person=world[IN_ROOM(victim)].people;person;person=next) {
    next=person->next_in_room;
    if (FIGHTING(person)==victim) stop_fighting(person);
  }
  send_to_char(victim,"You turn to stone! You cannot act and gain DR 10. Only flesh to stone or wish can restore you; death also ends it. Type suicide, then suicide confirm, to die.\r\n");
  act("$n turns to stone!",FALSE,victim,NULL,NULL,TO_ROOM);
  if (!IS_NPC(victim)) save_char(victim,0);
}

void monster_petrify_hit(struct char_data *ch, struct char_data *victim)
{
  if (ch && IS_NPC(ch) && ch->monster_petrify.method==3)
    monster_petrify_target(ch,victim);
}

bool monster_petrify_round(struct char_data *ch)
{
  struct char_data *victim; struct monster_area_context area; size_t i; long source_id;
  if (!ch || !IS_NPC(ch) || !(victim=FIGHTING(ch)) || IN_ROOM(ch)==NOWHERE ||
      IN_ROOM(ch)!=IN_ROOM(victim) || !ch->monster_petrify.chance || !ch->monster_petrify.dc ||
      !AWAKE(ch) || AFF_FLAGGED(ch,AFF_PETRIFIED) || AFF_FLAGGED(ch,AFF_PARALYZED) ||
      AFF_FLAGGED(ch,AFF_STUN) || AFF_FLAGGED(ch,AFF_DAZED) || MOB_FLAGGED(ch,MOB_NO_AI)) return FALSE;
  if (ch->monster_petrify.method==1) {
    if (!AFF_FLAGGED(victim,AFF_BLIND) && !affected_by_spell(victim,AFFECT_BLINDFOLD) &&
        AWAKE(victim) && combat_distance(ch,victim)<=30 && CAN_SEE(victim,ch))
      monster_petrify_target(ch,victim);
    return FALSE;
  }
  if (ch->monster_petrify.method!=2 || !is_action_available(ch,atSTANDARD,FALSE) ||
      !monster_area_begin(ch,victim,AFFECT_MONSTER_PETRIFIED,&area)) return FALSE;
  source_id=GET_ID(ch); USE_STANDARD_ACTION(ch);
  act("$n exhales a petrifying breath!",FALSE,ch,NULL,NULL,TO_ROOM);
  for (i=0;i<area.count;i++) {
    victim=find_char(area.target_ids[i]);
    if (victim && victim!=ch && IN_ROOM(victim)==IN_ROOM(ch) && aoeOK(ch,victim,AFFECT_MONSTER_PETRIFIED))
      monster_petrify_target(ch,victim);
    if (find_char(source_id)!=ch) break;
  }
  monster_area_end(find_char(source_id)==ch ? ch : NULL,&area);
  return TRUE;
}

/* Forced movement changes only the pair's separation and never moves rooms. */
bool monster_displace_hit(struct char_data *ch, struct char_data *victim, int which)
{
  struct combat_distance_data *entry;
  int distance, next, chance, feet;
  if (!ch || !victim || !IS_NPC(ch) || which<0 || which>1 || ch==victim ||
      IN_ROOM(ch)==NOWHERE || IN_ROOM(ch)!=IN_ROOM(victim) ||
      GRAPPLE_TARGET(ch) || GRAPPLE_ATTACKER(ch) || GRAPPLE_TARGET(victim) || GRAPPLE_ATTACKER(victim) ||
      affected_by_spell(ch,AFFECT_MONSTER_CONTAINED) || affected_by_spell(victim,AFFECT_MONSTER_CONTAINED) ||
      AFF_FLAGGED(victim,AFF_FREE_MOVEMENT) || legendary_grounded(victim)) return FALSE;
  chance=ch->monster_displace[which].chance; feet=ch->monster_displace[which].feet;
  if (chance<1 || chance>100 || feet<1 || feet>100 || rand_number(1,100)>chance) return FALSE;
  distance=combat_distance(ch,victim);
  if (distance<0) return FALSE;
  next=which ? MIN(ROOM_SIZE(IN_ROOM(ch)),distance+feet) : MAX(0,distance-feet);
  if (next==distance || combat_maneuver_check(ch,victim,COMBAT_MANEUVER_TYPE_FORCED_MOVEMENT,0)<=0) return FALSE;
  start_combat_distance(ch,victim); entry=find_combat_distance(ch,victim);
  if (!entry) return FALSE;
  entry->distance=next;
  act(which ? "$n pushes you away!" : "$n pulls you closer!",FALSE,ch,NULL,victim,TO_VICT);
  return TRUE;
}

/* Rock and trample use the regular action, attack, damage and area rules. */
bool monster_rock_trample_round(struct char_data *ch, int which)
{
  struct char_data *target,*victim; struct monster_area_context area;
  long source_id; size_t i;
  if (!ch || !IS_NPC(ch) || which<0 || which>1 || !(target=FIGHTING(ch)) ||
      IN_ROOM(ch)==NOWHERE || IN_ROOM(ch)!=IN_ROOM(target) ||
      !ch->monster_special[which].chance || !ch->monster_special[which].die ||
      !ch->monster_special[which].dc || !ch->monster_special[which].recharge ||
      ch->char_specials.monster_special_ready[which]>time(NULL) ||
      !is_action_available(ch,atSTANDARD,FALSE) ||
      (which && !is_action_available(ch,atMOVE,FALSE)) ||
      rand_number(1,100)>ch->monster_special[which].chance) return FALSE;
  if (!which && (combat_distance(ch,target)>60 || combat_distance(ch,target)<0)) return FALSE;
  if (which && !monster_area_begin(ch,target,AFFECT_MONSTER_CONTAINED,&area)) return FALSE;
  source_id=GET_ID(ch);
  ch->char_specials.monster_special_ready[which]=time(NULL)+6*ch->monster_special[which].recharge;
  if (which) { USE_FULL_ROUND_ACTION(ch); }
  else USE_STANDARD_ACTION(ch);
  if (!which)
  {
    act("$n hurls a rock at you!",FALSE,ch,NULL,target,TO_VICT);
    if (attack_roll(ch,target,ATTACK_TYPE_RANGED,FALSE,1)>0) {
      bool caught=FALSE;
      if (IS_NPC(target) && target->monster_rock_catching && GET_SIZE(target)>=SIZE_LARGE &&
          AWAKE(target) && CAN_SEE(target,ch) && target->char_specials.monster_rock_catch_ready<=time(NULL)) {
        int dc=GET_SIZE(ch)>=SIZE_GARGANTUAN ? 25 : GET_SIZE(ch)>=SIZE_HUGE ? 20 : 15;
        target->char_specials.monster_rock_catch_ready=time(NULL)+6;
        caught=savingthrow_destiny(ch,target,SAVING_REFL,dc,0);
      }
      if (caught) act("$n catches the rock!",FALSE,target,NULL,NULL,TO_ROOM);
      else damage(ch,target,dice(1,ch->monster_special[which].die),TYPE_UNDEFINED,DAM_BLUDGEON,FALSE);
    }
    return TRUE;
  }
  for (i=0;i<area.count;i++)
  {
    int amount;
    victim=find_char(area.target_ids[i]);
    if (!victim || victim==ch || IN_ROOM(victim)!=IN_ROOM(ch) || GET_SIZE(victim)>=GET_SIZE(ch) ||
        !aoeOK(ch,victim,AFFECT_MONSTER_CONTAINED)) continue;
    amount=dice(1,ch->monster_special[which].die)+MAX(0,GET_STR_BONUS(ch)*3/2);
    if (savingthrow_destiny(ch,victim,SAVING_REFL,ch->monster_special[which].dc,0)) amount/=2;
    act("$n tramples over you!",FALSE,ch,NULL,victim,TO_VICT);
    damage(ch,victim,amount,TYPE_TRAMPLE,DAM_BLUDGEON,FALSE);
    if (find_char(source_id)!=ch) break;
  }
  monster_area_end(find_char(source_id)==ch ? ch : NULL,&area);
  return TRUE;
}

/* Grapple holds share their lifecycle with the ordinary grapple system.  Web
 * uses SPELL_WEB so the usual freedom and dispelling effects can remove it. */
bool monster_remaining_round(struct char_data *ch, int which)
{
  struct char_data *victim;
  struct affected_type af;
  struct monster_area_context area;
  long source_id;
  size_t i;
  bool active;
  if (!ch || !IS_NPC(ch) || which<2 || which>6 || which==4 ||
      !(victim=FIGHTING(ch)) || IN_ROOM(ch)==NOWHERE || IN_ROOM(ch)!=IN_ROOM(victim) ||
      !ch->monster_special[which].chance || !ch->monster_special[which].die ||
      !ch->monster_special[which].dc || !ch->monster_special[which].recharge) return FALSE;
  active=which==6 && affected_by_spell(ch,AFFECT_MONSTER_WHIRLWIND);
  if (ch->char_specials.monster_special_ready[which]>time(NULL) ||
      (which==6 && !active && ch->char_specials.monster_whirlwind_cooldown>time(NULL)) ||
      !is_action_available(ch,atSTANDARD,FALSE) ||
      (!active && rand_number(1,100)>ch->monster_special[which].chance)) return FALSE;
  if (which==2 || which==3)
  {
    victim=GRAPPLE_TARGET(ch);
    if (!victim || GRAPPLE_ATTACKER(victim)!=ch || IN_ROOM(ch)!=IN_ROOM(victim) ||
        AFF_FLAGGED(victim,AFF_FREE_MOVEMENT) || affected_by_spell(victim,AFFECT_MONSTER_CHOKE)) return FALSE;
    new_affect(&af); af.spell=AFFECT_MONSTER_CHOKE; af.duration=-1;
    af.epic_source=GET_ID(ch); af.specific=which;
    affect_to_char(victim,&af);
    USE_STANDARD_ACTION(ch);
    ch->char_specials.monster_special_ready[which]=time(NULL)+6*ch->monster_special[which].recharge;
    act(which==2 ? "$n smothers you, cutting off your air!" : "$n tightens a strangling hold on you!",FALSE,ch,NULL,victim,TO_VICT);
    return TRUE;
  }
  if (which==5)
  {
    if (combat_distance(ch,victim)>60 || combat_distance(ch,victim)<0 ||
        MOB_FLAGGED(victim,MOB_NOGRAPPLE) || AFF_FLAGGED(victim,AFF_FREE_MOVEMENT) ||
        affected_by_spell(victim,PSIONIC_SLIP_THE_BONDS) || affected_by_spell(victim,SPELL_WEB)) return FALSE;
    USE_STANDARD_ACTION(ch);
    ch->char_specials.monster_special_ready[which]=time(NULL)+6*ch->monster_special[which].recharge;
    act("$n shoots a sticky web at you!",FALSE,ch,NULL,victim,TO_VICT);
    if (!savingthrow_destiny(ch,victim,SAVING_REFL,ch->monster_special[which].dc,SPELL_WEB))
    {
      new_affect(&af); af.spell=SPELL_WEB; af.duration=ch->monster_special[which].die;
      SET_BIT_AR(af.bitvector,AFF_ENTANGLED); affect_to_char(victim,&af);
      send_to_char(victim,"You are caught in sticky webbing!\r\n");
    }
    return TRUE;
  }
  if (!monster_area_begin(ch,victim,AFFECT_MONSTER_WHIRLWIND,&area)) return FALSE;
  source_id=GET_ID(ch);
  if (!active)
  {
    ch->char_specials.monster_whirlwind_cooldown=time(NULL)+6*(3+ch->monster_special[which].recharge);
    new_affect(&af); af.spell=AFFECT_MONSTER_WHIRLWIND; af.duration=3;
    SET_BIT_AR(af.bitvector,AFF_FLYING); affect_to_char(ch,&af);
    act("$n transforms into a violent whirlwind!",FALSE,ch,NULL,NULL,TO_ROOM);
  }
  ch->char_specials.monster_special_ready[which]=time(NULL)+6;
  USE_STANDARD_ACTION(ch);
  for (i=0;i<area.count;i++)
  {
    int amount;
    victim=find_char(area.target_ids[i]);
    if (!victim || victim==ch || IN_ROOM(victim)!=IN_ROOM(ch) ||
        !aoeOK(ch,victim,AFFECT_MONSTER_WHIRLWIND)) continue;
    amount=dice(1,ch->monster_special[which].die);
    if (savingthrow_destiny(ch,victim,SAVING_REFL,ch->monster_special[which].dc,0)) amount/=2;
    act("$n's whirling winds batter you!",FALSE,ch,NULL,victim,TO_VICT);
    damage(ch,victim,amount,TYPE_UNDEFINED,DAM_BLUDGEON,FALSE);
    if (find_char(source_id)!=ch) break;
  }
  monster_area_end(find_char(source_id)==ch ? ch : NULL,&area);
  return TRUE;
}

/* Resolve the configured riders exactly once per successful physical hit.
 * Return -1 if retaliation kills the attacker, 1 if the victim dies. */
static int monster_weapon_hit_riders(struct char_data *ch, struct char_data *victim,
                                      int attack_type, bool unarmed, bool critical)
{
  long attacker_id, victim_id;
  if (!ch || !victim || attack_type == ATTACK_TYPE_PSIONICS ||
      attack_type == ATTACK_TYPE_ELDRITCH_BLAST) return 0;
  if ((!IS_NPC(ch) || (!ch->monster_ability_damage.ability && !ch->monster_bleed.chance &&
                       !ch->monster_displace[0].chance && !ch->monster_displace[1].chance && !ch->monster_special[4].chance && !ch->monster_attach_chance && !ch->monster_poison.type && !ch->monster_paralysis.chance && !ch->monster_petrify.method && !ch->monster_grab_chance && !ch->monster_heat_die && !ch->monster_burn.die && !ch->monster_curse.chance && !ch->monster_disease.type && !ch->monster_energy_drain.levels && !ch->monster_restriction[1].chance)) &&
      (!IS_NPC(victim) || (!victim->monster_burn.die && !victim->monster_heat_die && !victim->monster_poison.type && !victim->monster_poisonous_blood.type))) return 0;
  attacker_id = GET_ID(ch); victim_id = GET_ID(victim);
  if (critical && !unarmed && IS_NPC(victim) && victim->monster_poisonous_blood.type &&
      attack_type!=ATTACK_TYPE_RANGED && combat_distance(ch,victim)>=0 && combat_distance(ch,victim)<=5)
  {
    struct obj_data *w = attack_type==ATTACK_TYPE_OFFHAND || attack_type==ATTACK_TYPE_OFFHAND_SNEAK ?
      GET_EQ(ch,WEAR_WIELD_OFFHAND) : (GET_EQ(ch,WEAR_WIELD_2H) ? GET_EQ(ch,WEAR_WIELD_2H) : GET_EQ(ch,WEAR_WIELD_1));
    if (w && GET_OBJ_TYPE(w)==ITEM_WEAPON && GET_WEAPON_TYPE(w)>=0 && GET_WEAPON_TYPE(w)<NUM_WEAPON_TYPES &&
        IS_SET(weapon_list[GET_WEAPON_TYPE(w)].damageTypes,DAMAGE_TYPE_SLASHING|DAMAGE_TYPE_PIERCING) &&
        !IS_SET(weapon_list[GET_WEAPON_TYPE(w)].weaponFlags,WEAPON_FLAG_REACH)) {
      act("$N's poisonous blood sprays over you!",FALSE,ch,NULL,victim,TO_CHAR);
      monster_apply_poison(victim,ch,victim->monster_poisonous_blood.type,victim->monster_poisonous_blood.chance,
                           victim->monster_poisonous_blood.save,victim->monster_poisonous_blood.dc);
      if (find_char(attacker_id)!=ch) return -1;
      if (find_char(victim_id)!=victim) return 1;
    }
  }

  if (monster_energy_drain_hit(ch,victim,critical)) return 1;
  monster_entrap_hit(ch,victim);
  monster_ability_damage_hit(ch, victim);
  if (find_char(attacker_id) != ch) return -1;
  if (find_char(victim_id) != victim) return 1;
  monster_curse_hit(ch, victim);
  if (IS_NPC(ch) && ch->monster_disease.type && ch->monster_disease.chance > 0 &&
      rand_number(1,100) <= ch->monster_disease.chance)
    disease_expose(ch, victim, ch->monster_disease.type, ch->monster_disease.dc);
  monster_bleed_hit(ch, victim);
  if (find_char(attacker_id) != ch) return -1;
  if (find_char(victim_id) != victim) return 1;
  if (attack_type != ATTACK_TYPE_RANGED)
  {
    if (IS_NPC(ch) && (ch->monster_poison.delivery==2 || (ch->monster_poison.delivery==1 && unarmed)))
      monster_poison_hit(ch,victim);
    if (unarmed && IS_NPC(victim) && victim->monster_poison.delivery==1)
      monster_poison_hit(victim,ch);
    if (find_char(attacker_id)!=ch) return -1;
    if (find_char(victim_id)!=victim) return 1;
    if (IS_NPC(ch) && !monster_displace_hit(ch,victim,0)) monster_displace_hit(ch,victim,1);
    monster_paralysis_hit(ch,victim);
    monster_petrify_hit(ch,victim);
    if (IS_NPC(ch) && ch->monster_special[4].chance &&
        rand_number(1,100)<=ch->monster_special[4].chance)
      perform_knockdown(ch,victim,SKILL_TRIP,FALSE,TRUE);
    if (find_char(attacker_id)!=ch) return -1;
    if (find_char(victim_id)!=victim) return 1;
    if (IS_NPC(ch) && ch->monster_grab_chance &&
        rand_number(1,100)<=ch->monster_grab_chance &&
        !GRAPPLE_TARGET(ch) && !GRAPPLE_ATTACKER(ch) && !GRAPPLE_TARGET(victim) && !GRAPPLE_ATTACKER(victim) &&
        !AFF_FLAGGED(victim,AFF_FREE_MOVEMENT) && !HAS_SUBRACE(victim,SUBRACE_SWARM) &&
        !(IS_NPC(victim) && MOB_FLAGGED(victim,MOB_NOGRAPPLE)) &&
        combat_maneuver_check(ch,victim,COMBAT_MANEUVER_TYPE_INIT_GRAPPLE,0)>0)
    {
      set_grapple(ch,victim);
      act("$n grabs and grapples you!",FALSE,ch,NULL,victim,TO_VICT);
      if (monster_constrict(ch,victim)<0 || find_char(victim_id)!=victim) return 1;
    }
    monster_attach_hit(ch, victim);
    if (IS_NPC(ch) && GRAPPLE_TARGET(ch)==victim && ch->monster_restriction[2].chance)
      monster_swallow_attempt(ch,TRUE);
    if (IS_NPC(ch) && ch->monster_heat_die>0 && ch->monster_heat_die<=100 &&
        (damage(ch,victim,dice(1,ch->monster_heat_die),TYPE_UNDEFINED,DAM_FIRE,FALSE)<0 || find_char(victim_id)!=victim)) return 1;
    if (find_char(attacker_id)!=ch) return -1;
    if (unarmed && IS_NPC(victim) && victim->monster_heat_die>0 && victim->monster_heat_die<=100 &&
        (damage(victim,ch,dice(1,victim->monster_heat_die),TYPE_UNDEFINED,DAM_FIRE,FALSE)<0 || find_char(attacker_id)!=ch)) return -1;
    if (find_char(victim_id)!=victim) return 1;
    if (monster_burn_hit(ch, victim) < 0 || find_char(victim_id) != victim) return 1;
    if (find_char(attacker_id) != ch) return -1;
    if (unarmed && (monster_burn_hit(victim, ch) < 0 || find_char(attacker_id) != ch)) return -1;
  }
  return 0;
}

static int perform_natural_attack_with_die(struct char_data *ch, int mode, int phase, int attack_type,
                                    int total_natural_attacks, bool secondary, int damage_die)
{
  struct char_data *vict = NULL;
  int attack_mod = 0;
  int dam = 0;
  int elemental_dam = 0;
  int dam_type = natural_attack_damage_type(attack_type);
  int w_type = natural_attack_w_type(attack_type);
  bool charge_strike = FALSE;

  if (!ch)
    return 0;

  if (secondary)
    attack_mod = HAS_FEAT(ch, FEAT_MULTIATTACK) ? -2 : -5;

  if (mode == 0)
  {
    if (!valid_fight_cond(ch, FALSE))
      return 0;
    if (phase != 0 && phase != 1)
      return 0;

    vict = FIGHTING(ch);
    if (!combat_attack_in_range(ch, vict, attack_type, NULL)) return 0;
    if (IS_NPC(ch) && ch->char_specials.monster_charge_pending)
    { charge_strike=TRUE; ch->char_specials.monster_charge_pending=FALSE; }
    if (attack_roll(ch, vict, attack_type, FALSE, 1) + attack_mod > 0)
    {
      dam = damage_die > 0 && damage_die <= 100 ? dice(1,damage_die) : natural_attack_damage_roll(ch, attack_type);
      dam += natural_attack_strength_bonus(ch, total_natural_attacks, secondary);
      if (IS_NPC(ch)) dam += ch->monster_powerful_blows;
      if (charge_strike && ch->monster_powerful_charge_die > 0 && ch->monster_powerful_charge_die <= 100)
        dam += dice(1,ch->monster_powerful_charge_die);
      if (attack_type == ATTACK_TYPE_PRIMARY_EVO_CLAWS && vict &&
          affected_by_spell(ch, SKILL_DRHRT_CLAWS) &&
          get_effective_draconic_bloodline_level(ch) >= 11)
      {
        elemental_dam = add_draconic_claws_elemental_damage(ch, vict);
        dam += elemental_dam;
      }
      if(epic_natural_avoidance(ch,vict,w_type,dam_type,attack_type)) return 0;
      int damage_result=damage(ch, vict, dam, w_type, dam_type, attack_type);
      ch->epic_prechecked_victim=0;
      if(damage_result<0) return -1;
      if (monster_weapon_hit_riders(ch, vict, attack_type, TRUE, FALSE) != 0) return -1;
      if (IS_NPC(ch) && attack_type==ATTACK_TYPE_PRIMARY_EVO_CLAWS && ch->monster_rend_die>0 &&
          ch->monster_rend_die<=100)
      {
        if (ch->char_specials.monster_rend_until<=time(NULL))
        { ch->char_specials.monster_rend_hits=0; ch->char_specials.monster_rend_target=0;
          ch->char_specials.monster_rend_used=FALSE; ch->char_specials.monster_rend_until=time(NULL)+6; }
        if (!ch->char_specials.monster_rend_used && ch->char_specials.monster_rend_target!=GET_ID(vict))
        { ch->char_specials.monster_rend_target=GET_ID(vict); ch->char_specials.monster_rend_hits=0; }
        if (!ch->char_specials.monster_rend_used && ++ch->char_specials.monster_rend_hits>=2)
        {
          ch->char_specials.monster_rend_used=TRUE;
          act("$n tears into you with a savage rend!",FALSE,ch,NULL,vict,TO_VICT);
          long attacker_id=GET_ID(ch), victim_id=GET_ID(vict);
          if (damage(ch,vict,dice(1,ch->monster_rend_die),TYPE_UNDEFINED,DAM_SLICE,FALSE)<0 ||
              find_char(attacker_id)!=ch || find_char(victim_id)!=vict) return -1;
        }
      }
      damage_shield_check(ch, vict, attack_type, TRUE, dam_type);
      return dam;
    }

    damage(ch, vict, 0, w_type, dam_type, attack_type);
    return 0;
  }

  if (mode == 2)
  {
    send_to_char(ch, "%s, Attack Bonus:  %d; Damage Dice: varies by size; STR bonus: %s\r\n",
                 attack_types[attack_type], compute_attack_bonus(ch, ch, attack_type) + attack_mod,
                 secondary ? "1/2" : (total_natural_attacks <= 1 ? "1-1/2" : "full"));
  }

  return 0;
}

int perform_natural_attack(struct char_data *ch, int mode, int phase, int attack_type,
                           int total_natural_attacks, bool secondary)
{
  return perform_natural_attack_with_die(ch,mode,phase,attack_type,total_natural_attacks,secondary,0);
}

/* Rake is available once per six-second round during a grapple or pounce. */
void monster_rake_attacks(struct char_data *ch, bool pounce)
{
  int i; long attacker_id, victim_id; struct char_data *victim;
  if (!ch || !IS_NPC(ch) || ch->monster_rake_count<1 || ch->monster_rake_count>4 ||
      !(victim=FIGHTING(ch)) || IN_ROOM(ch)==NOWHERE || IN_ROOM(ch)!=IN_ROOM(victim) ||
      (!pounce && (GRAPPLE_TARGET(ch)!=victim || !AFF_FLAGGED(ch,AFF_GRAPPLED))) ||
      !AWAKE(ch) || IS_CASTING(ch) || AFF_FLAGGED(ch,AFF_STUN) || AFF_FLAGGED(ch,AFF_PARALYZED) ||
      AFF_FLAGGED(ch,AFF_DAZED) || AFF_FLAGGED(ch,AFF_NAUSEATED) ||
      ch->char_specials.monster_rake_ready>time(NULL)) return;
  ch->char_specials.monster_rake_ready=time(NULL)+6;
  attacker_id=GET_ID(ch); victim_id=GET_ID(victim);
  for (i=0;i<ch->monster_rake_count;i++)
  {
    if (perform_natural_attack_with_die(ch,0,0,ATTACK_TYPE_PRIMARY_EVO_CLAWS,ch->monster_rake_count,TRUE,ch->monster_rake_die)<0 ||
        find_char(attacker_id)!=ch || find_char(victim_id)!=victim || FIGHTING(ch)!=victim) break;
  }
}

static int feral_mutagen_damage_roll(struct char_data *ch, int attack_type)
{
  switch (attack_type)
  {
  case ATTACK_TYPE_PRIMARY_EVO_CLAWS:
    /* Feral Mutagen claws are one size step stronger than generic claws. */
    return natural_attack_roll_by_size(ATTACK_TYPE_PRIMARY_EVO_BITE, GET_SIZE(ch));
  case ATTACK_TYPE_PRIMARY_EVO_BITE:
    switch (GET_SIZE(ch))
    {
    case SIZE_FINE:
      return dice(1, 2);
    case SIZE_DIMINUTIVE:
      return dice(1, 3);
    case SIZE_TINY:
      return dice(1, 4);
    case SIZE_SMALL:
      return dice(1, 6);
    case SIZE_LARGE:
      return dice(2, 6);
    case SIZE_HUGE:
      return dice(2, 8);
    case SIZE_GARGANTUAN:
      return dice(4, 6);
    case SIZE_COLOSSAL:
      return dice(4, 8);
    case SIZE_MEDIUM:
    default:
      return dice(1, 8);
    }
  }

  return natural_attack_damage_roll(ch, attack_type);
}

static int perform_feral_mutagen_attack(struct char_data *ch, int mode, int phase, int attack_type,
                                        int total_natural_attacks)
{
  struct char_data *vict = NULL;
  int dam = 0;
  int dam_type = natural_attack_damage_type(attack_type);
  int w_type = natural_attack_w_type(attack_type);

  if (!ch)
    return 0;

  if (mode == 0)
  {
    if (!valid_fight_cond(ch, FALSE))
      return 0;
    if (phase != 0 && phase != 1)
      return 0;

    vict = FIGHTING(ch);
    if (attack_roll(ch, vict, attack_type, FALSE, 1) > 0)
    {
      dam = feral_mutagen_damage_roll(ch, attack_type);
      dam += natural_attack_strength_bonus(ch, total_natural_attacks, FALSE);
      if(epic_natural_avoidance(ch,vict,w_type,dam_type,attack_type)) return 0;
      int damage_result=damage(ch, vict, dam, w_type, dam_type, attack_type);
      ch->epic_prechecked_victim=0;
      if(damage_result<0) return -1;
      if (monster_weapon_hit_riders(ch, vict, attack_type, TRUE, FALSE) != 0) return -1;
      damage_shield_check(ch, vict, attack_type, TRUE, dam_type);
      return dam;
    }

    damage(ch, vict, 0, w_type, dam_type, attack_type);
    return 0;
  }

  if (mode == 2)
  {
    send_to_char(ch,
                 "%s (Feral Mutagen), Attack Bonus:  %d; Damage Dice: varies by size; STR "
                 "bonus: full\r\n",
                 attack_types[attack_type], compute_attack_bonus(ch, ch, attack_type));
  }

  return 0;
}

/* local (file scope only) variables */
static struct char_data *next_combat_list = NULL;

/* local file scope utility functions */
struct obj_data *get_wielded(struct char_data *ch, int attack_type);
static void perform_group_gain(struct char_data *ch, int base, struct char_data *victim);
static void dam_message(int dam, struct char_data *ch, struct char_data *victim, int w_type,
                        int offhand);
static void make_corpse(struct char_data *ch, struct char_data *killer);
#if !defined(CAMPAIGN_FR) && !defined(CAMPAIGN_DL)
static void change_alignment(struct char_data *ch, struct char_data *victim);
#endif
static void group_gain(struct char_data *ch, struct char_data *victim);
static void solo_gain(struct char_data *ch, struct char_data *victim);
/** @todo refactor this function name */
static char *replace_string(const char *str, const char *weapon_singular,
                            const char *weapon_plural);

#define IS_WEAPON(type) (((type) >= TOP_ATTACK_TYPES) && ((type) < BOT_WEAPON_TYPES))

/************ utility functions *********************/

/* function to create/initialize/reset the condensed combat mode */
void init_condensed_combat_data(struct char_data *ch)
{
  /* if we don't have a structure allocated, do it now */
  if (!CNDNSD(ch))
  {
    struct condensed_combat_data *combat_data = NULL;

    CREATE(combat_data, struct condensed_combat_data, 1);

    CNDNSD(ch) = combat_data;
  }

  /* initialize the combat data every time we hit this function */

  /* attacker */
  CNDNSD(ch)->num_times_attacking = 0;
  CNDNSD(ch)->num_times_hit_targets = 0;
  CNDNSD(ch)->num_times_hit_targets_ranged = 0;
  CNDNSD(ch)->num_times_hit_targets_melee = 0;
  CNDNSD(ch)->num_times_performed_deathblow = 0;
  CNDNSD(ch)->damage_inflicted = 0;

  /* target/victim */
  CNDNSD(ch)->num_times_others_attack_you = 0;
  CNDNSD(ch)->num_times_shieldblock = 0;
  CNDNSD(ch)->num_times_parry = 0;
  CNDNSD(ch)->num_times_glance = 0;
  CNDNSD(ch)->num_times_dodge = 0;
  CNDNSD(ch)->num_times_hit_by_others = 0;
  CNDNSD(ch)->num_times_hit_by_others_ranged = 0;
  CNDNSD(ch)->num_times_hit_by_others_melee = 0;
  CNDNSD(ch)->damage_received = 0;

  CNDNSD(ch)->num_targets_hit_by_your_spells = 0;
  CNDNSD(ch)->num_times_hit_by_spell = 0;

  /* all done */
  return;
}

/* simple utility function to check if ch is tanking */
bool is_tanking(struct char_data *ch)
{
  struct char_data *vict;
  for (vict = world[ch->in_room].people; vict; vict = vict->next_in_room)
  {
    if (FIGHTING(vict) == ch &&
        (MOB_FLAGGED(vict, MOB_RANGED_ATTACK) || formation_can_melee_target(vict, ch)) &&
        combat_attack_in_range(vict, ch, ATTACK_TYPE_PRIMARY, NULL))
      return TRUE;
  }

  return FALSE;
}

/* code to check if vict is going to be auto-rescued by someone while
 being attacked by ch */
void guard_check(struct char_data *ch, struct char_data *vict)
{
  struct char_data *tch;
  struct char_data *next_tch;

  if (!ch || !vict)
    return;

  if (ROOM_FLAGGED(ch->in_room, ROOM_SINGLEFILE))
    return;

  for (tch = world[ch->in_room].people; tch; tch = next_tch)
  {
    next_tch = tch->next_in_room;
    if (!tch)
      continue;
    if (tch == ch || tch == vict)
      continue;
    if (IS_NPC(tch))
      continue;
    if (GET_POS(tch) < POS_FIGHTING)
      continue;
    if (AFF_FLAGGED(tch, AFF_BLIND) && !has_blindsight(tch))
      continue;
    /*  Require full round action availability to guard.  */
    if (!is_action_available(tch, atSTANDARD, FALSE) || !is_action_available(tch, atMOVE, FALSE))
      continue;

    /* vict = guarded individual, tch = guard */
    if (GUARDING(tch) == vict)
    {
      /* This MUST be changed.  Skills are obsolete.
         Set to a flat 70% chance for now. */
      if (rand_number(1, 100) > 70)
      {
        GUI_CMBT_OPEN(vict);
        act("$N fails to guard you.", FALSE, vict, 0, tch, TO_CHAR);
        GUI_CMBT_CLOSE(vict);

        GUI_CMBT_OPEN(tch);
        act("You fail to guard $n.", FALSE, vict, 0, tch, TO_VICT);
        GUI_CMBT_CLOSE(tch);
      }
      else
      {
        GUI_CMBT_OPEN(vict);
        act("$N protects you from attack!", FALSE, vict, 0, tch, TO_CHAR);
        GUI_CMBT_CLOSE(vict);

        GUI_CMBT_NOTVICT_OPEN(vict, tch);
        act("$N guards $n succesfully.", FALSE, vict, 0, tch, TO_NOTVICT);
        GUI_CMBT_NOTVICT_CLOSE(vict, tch);

        GUI_CMBT_OPEN(tch);
        act("You guard $n succesfully.", FALSE, vict, 0, tch, TO_VICT);
        GUI_CMBT_CLOSE(tch);

        perform_rescue(tch, vict);
        return;
      }
    }
  }
}

/* rewritten subfunction
   the engine for fleeing */
void perform_flee(struct char_data *ch)
{
  perform_flee_direction(ch, -1);
}

/* Both random and chosen-direction retreats must use the same action,
 * movement and combat-cleanup rules. Negative direction means random. */
void perform_flee_direction(struct char_data *ch, int direction)
{
  int i, found = 0, fleeOptions[DIR_COUNT];
  struct char_data *k, *temp;

  if (direction < -1 || direction >= DIR_COUNT)
    return;
  if (grapple_attachment_holds(ch))
  {
    send_to_char(ch, "You must break or release the attachment before fleeing!\r\n");
    return;
  }


  if (legendary_grounded(ch))
  {
    send_to_char(ch, "The grounding lance prevents your escape!\r\n");
    return;
  }

  /* disqualifications? */
  if (AFF_FLAGGED(ch, AFF_STUN) || AFF_FLAGGED(ch, AFF_DAZED) || AFF_FLAGGED(ch, AFF_PARALYZED) ||
      char_has_mud_event(ch, eSTUNNED))
  {
    GUI_CMBT_OPEN(ch);
    send_to_char(ch, "You try to flee, but you are unable to move!\r\n");
    GUI_CMBT_CLOSE(ch);

    GUI_CMBT_NOTVICT_OPEN(ch, NULL);
    act("$n attempts to flee, but is unable to move!", TRUE, ch, 0, 0, TO_ROOM);
    GUI_CMBT_NOTVICT_CLOSE(ch, NULL);
    return;
  }

  /* got to be in a position to flee */
  if (GET_POS(ch) <= POS_SITTING)
  {
    GUI_CMBT_OPEN(ch);
    send_to_char(ch, "You need to be standing to flee!\r\n");
    GUI_CMBT_CLOSE(ch);
    return;
  }

  if (!is_action_available(ch, atMOVE, TRUE) && !HAS_FEAT(ch, FEAT_COWARDLY))
  {
    GUI_CMBT_OPEN(ch);
    send_to_char(ch, "You need a move action to flee!\r\n");
    GUI_CMBT_CLOSE(ch);
    return;
  }

  // first find which directions are fleeable
  for (i = 0; i < DIR_COUNT; i++)
  {
    if ((direction < 0 || direction == i) && CAN_GO(ch, i))
    {
      fleeOptions[found] = i;
      found++;
    }
  }

  // no actual fleeable directions
  if (!found)
  {
    GUI_CMBT_OPEN(ch);
    send_to_char(ch, "You have no route of escape!\r\n");
    GUI_CMBT_CLOSE(ch);
    return;
  }

  /* cost */
  if (!HAS_FEAT(ch, FEAT_COWARDLY))
    USE_MOVE_ACTION(ch);

  // not fighting?  no problems
  if (!FIGHTING(ch))
  {
    send_to_char(ch, "You quickly flee the area...\r\n");
    act("$n quickly flees the area!", TRUE, ch, 0, 0, TO_ROOM);

    // pick a random direction
    do_simple_move(ch, fleeOptions[rand_number(0, found - 1)], 3);
  }

  else
  {
    GUI_CMBT_OPEN(ch);
    send_to_char(ch, "You attempt to flee:  ");
    GUI_CMBT_CLOSE(ch);

    GUI_CMBT_NOTVICT_OPEN(ch, NULL);
    act("$n attempts to flee...", TRUE, ch, 0, 0, TO_ROOM);
    GUI_CMBT_NOTVICT_CLOSE(ch, NULL);

    // ok beat all odds, fleeing

    // pick a random direction
    if (do_simple_move(ch, fleeOptions[rand_number(0, found - 1)], 3))
    {
      GUI_CMBT_OPEN(ch);
      send_to_char(ch, "You quickly flee from combat...\r\n");
      GUI_CMBT_CLOSE(ch);

      GUI_CMBT_NOTVICT_OPEN(ch, NULL);
      act("$n quickly flees the battle!", TRUE, ch, 0, 0, TO_ROOM);
      GUI_CMBT_NOTVICT_CLOSE(ch, NULL);

      /* lets stop combat here, further consideration might be to continue
         ranged combat -zusuk */
      /* fleer */
      if (FIGHTING(ch))
        stop_fighting(ch);
      /* fighting fleer */
      for (k = combat_list; k; k = temp)
      {
        temp = k->next_fighting;
        if (FIGHTING(k) == ch)
          stop_fighting(k);
      }
    }
    else
    { // failure
      GUI_CMBT_OPEN(ch);
      send_to_char(ch, "You failed to flee the battle...\r\n");
      GUI_CMBT_CLOSE(ch);

      GUI_CMBT_NOTVICT_OPEN(ch, NULL);
      act("$n failed to flee the battle!", TRUE, ch, 0, 0, TO_ROOM);
      GUI_CMBT_NOTVICT_CLOSE(ch, NULL);

      /* Bard Swashbuckler: Agile Disengage - +4 AC for 3 rounds on failed flee */
      if (has_bard_agile_disengage(ch) && !is_affected_by_agile_disengage(ch))
      {
        call_magic(ch, ch, 0, AFFECT_BARD_AGILE_DISENGAGE, 0, CASTER_LEVEL(ch), CAST_INNATE);
      }
    }
  }
}

/* a function for removing sneak/hide/invisibility on a ch
   the forced variable is just used for greater invis */
void appear(struct char_data *ch, bool forced)
{
  epic_destiny_break_invisibility(ch);
  if (affected_by_spell(ch, SPELL_INVISIBLE))
    affect_from_char(ch, SPELL_INVISIBLE);

  if (AFF_FLAGGED(ch, AFF_SNEAK))
  {
    REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_SNEAK);
    send_to_char(ch, "You stop sneaking...\r\n");
    act("$n stops moving silently...", FALSE, ch, 0, 0, TO_ROOM);
  }

  if (AFF_FLAGGED(ch, AFF_HIDE))
  {
    REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_HIDE);
    send_to_char(ch, "You step out of the shadows...\r\n");
    act("$n steps out of the shadows...", FALSE, ch, 0, 0, TO_ROOM);
  }

  // this is a hack, so order in this function is important
  if (affected_by_spell(ch, SPELL_GREATER_INVIS))
  {
    if (forced)
    {
      affect_from_char(ch, SPELL_GREATER_INVIS);
      if (AFF_FLAGGED(ch, AFF_INVISIBLE))
        REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_INVISIBLE);
      send_to_char(ch, "You snap into visibility...\r\n");
      act("$n slowly fades into existence.", FALSE, ch, 0, 0, TO_ROOM);
    }
    else
      return;
  }

  if (affected_by_spell(ch, PSIONIC_SHADOW_BODY))
  {
    if (forced)
    {
      affect_from_char(ch, SPELL_INVISIBLE);
      if (AFF_FLAGGED(ch, AFF_INVISIBLE))
        REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_INVISIBLE);
      send_to_char(ch, "You snap into visibility...\r\n");
      act("$n slowly fades into existence.", FALSE, ch, 0, 0, TO_ROOM);
    }
    else
      return;
  }

  /* this has to come after greater_invis */
  if (AFF_FLAGGED(ch, AFF_INVISIBLE))
  {
    REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_INVISIBLE);
    send_to_char(ch, "You snap into visibility...\r\n");
    act("$n slowly fades into existence.", FALSE, ch, 0, 0, TO_ROOM);
  }
}

/*  has_dex_bonus_to_ac(attacker, ch)
 *  Helper function to determine if a char can apply his dexterity bonus to his AC. */
bool has_dex_bonus_to_ac(struct char_data *attacker, struct char_data *ch)
{
  if (!ch)
    return TRUE; // if (!attacker) return TRUE;

  /* conditions for losing dex to ch */

  /* ch is sleeping */
  if (!AWAKE(ch))
  {
    if (DEBUGMODE)
    {
      if (FIGHTING(ch))
      {
        send_to_char(ch, "has_dex_bonus_to_ac() - %s not awake  ", GET_NAME(ch));
        if (attacker)
          send_to_char(attacker, "has_dex_bonus_to_ac() - %s not awake  ", PERS(ch, attacker));
      }
    }
    return FALSE;
  }

  if (AFF_FLAGGED(ch, AFF_PINNED))
  {
    if (DEBUGMODE)
    {
      if (FIGHTING(ch))
      {
        send_to_char(ch, "has_dex_bonus_to_ac() - %s pinned  ", GET_NAME(ch));
        if (attacker)
          send_to_char(attacker, "has_dex_bonus_to_ac() - %s pinned  ", PERS(ch, attacker));
      }
    }
    return FALSE;
  }

  /* ch unable to see attacker WITHOUT blind-fighting feat */
  if (attacker)
  {
    if (!CAN_SEE(ch, attacker) && !HAS_FEAT(ch, FEAT_BLIND_FIGHT))
    {
      if (DEBUGMODE)
      {
        if (FIGHTING(ch))
        {
          send_to_char(ch, "has_dex_bonus_to_ac() - %s unable to see attacker  ", GET_NAME(ch));
          send_to_char(attacker, "has_dex_bonus_to_ac() - %s unable to see attacker  ",
                       PERS(ch, attacker));
        }
      }
      return FALSE;
    }
  }

  /* ch is flat-footed WITHOUT uncanny dodge feat or perk */
  if (((AFF_FLAGGED(ch, AFF_FLAT_FOOTED) ||
        get_char_affect_modifier(ch, PSIONIC_EXPOSE_WEAKNESS, APPLY_SPECIAL) >= 6) &&
       !HAS_FEAT(ch, FEAT_UNCANNY_DODGE) &&
       !has_uncanny_dodge(ch)))
  {
    if (DEBUGMODE)
    {
      if (FIGHTING(ch))
      {
        send_to_char(ch, "has_dex_bonus_to_ac() - %s flat-footed  ", GET_NAME(ch));
        if (attacker)
          send_to_char(attacker, "has_dex_bonus_to_ac() - %s flat-footed  ", PERS(ch, attacker));
      }
    }
    return FALSE;
  }

  /* ch is stunned */
  if (AFF_FLAGGED(ch, AFF_STUN) || char_has_mud_event(ch, eSTUNNED))
  {
    if (DEBUGMODE)
    {
      if (FIGHTING(ch))
      {
        send_to_char(ch, "has_dex_bonus_to_ac() - %s stunned  ", GET_NAME(ch));
        if (attacker)
          send_to_char(attacker, "has_dex_bonus_to_ac() - %s stunned  ", PERS(ch, attacker));
      }
    }
    return FALSE;
  }

  /* ch is paralyzed */
  if (AFF_FLAGGED(ch, AFF_PARALYZED))
  {
    if (DEBUGMODE)
    {
      if (FIGHTING(ch))
      {
        send_to_char(ch, "has_dex_bonus_to_ac() - %s paralyzed  ", GET_NAME(ch));
        if (attacker)
          send_to_char(attacker, "has_dex_bonus_to_ac() - %s paralyzed  ", PERS(ch, attacker));
      }
    }
    return FALSE;
  }

  /* ch is feinted */
  if (AFF_FLAGGED(ch, AFF_FEINTED) || affected_by_spell(ch, SKILL_FEINT))
  {
    if (DEBUGMODE)
    {
      if (FIGHTING(ch))
      {
        send_to_char(ch, "has_dex_bonus_to_ac() - %s feinted  ", GET_NAME(ch));
        if (attacker)
          send_to_char(attacker, "has_dex_bonus_to_ac() - %s feinted  ", PERS(ch, attacker));
      }
    }
    return FALSE;
  }

  if (DEBUGMODE)
  {
    if (FIGHTING(ch))
    {
      send_to_char(ch, "has_dex_bonus_to_ac() - %s -retained- dex bonus  ", GET_NAME(ch));
      if (attacker)
        send_to_char(attacker, "has_dex_bonus_to_ac() - %s -retained- dex bonus  ",
                     PERS(ch, attacker));
    }
  }
  return TRUE; /* ok, made it through, we DO have our dex bonus still */
}

/* our definition of flanking right now simply means the victim (ch's) target
   is not the attacker */
bool is_flanked(struct char_data *attacker, struct char_data *ch)
{
  /* some instant disqualifiers */
  if (!attacker)
    return FALSE;
  if (!ch)
    return FALSE;
  if (IS_NPC(ch) && ch->monster_senses[0]) return FALSE;

  if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_ONE_THOUGHT) && is_grouped_in_room(ch))
    return FALSE;

  if (affected_by_spell(ch, PSIONIC_UBIQUITUS_VISION))
    return FALSE;

  if (affected_by_spell(ch, SPELL_SHIELD_OF_FORTIFICATION) && fortification_blocks(ch, 4))
    return FALSE;

  if (HAS_SUBRACE(ch, SUBRACE_SWARM))
    return FALSE;

  /* Uncanny Dodge II perk prevents flanking */
  if (!IS_NPC(ch) && has_uncanny_dodge_2(ch))
    return FALSE;

  /* Inquisitor Master Tactician - allies can't be flanked */
  if (!IS_NPC(ch) && IN_ROOM(ch) != NOWHERE)
  {
    struct char_data *ally;
    for (ally = world[IN_ROOM(ch)].people; ally; ally = ally->next_in_room)
    {
      if (ally != ch && !IS_NPC(ally) && are_grouped(ch, ally) &&
          has_inquisitor_master_tactician(ally))
        return FALSE;
    }
  }

  if (affected_by_spell(ch, PSIONIC_EXPOSE_WEAKNESS) &&
      get_char_affect_modifier(ch, PSIONIC_EXPOSE_WEAKNESS, APPLY_SPECIAL) < 6 &&
      !HAS_FEAT(ch, FEAT_IMPROVED_UNCANNY_DODGE))
    return TRUE;

  /* most common scenario - check for both feat and perk */
  if (FIGHTING(ch) && (FIGHTING(ch) != attacker) && !HAS_FEAT(ch, FEAT_IMPROVED_UNCANNY_DODGE) &&
      !has_uncanny_dodge_2(ch))
    return TRUE;

  /* ok so ch is fighting AND it is not the attacker tanking, by default
   * this is flanked, but we have to check for improved uncanny dodge (feat or perk) */
  if (FIGHTING(ch) && (FIGHTING(ch) != attacker) &&
      (HAS_FEAT(ch, FEAT_IMPROVED_UNCANNY_DODGE) || has_uncanny_dodge_2(ch)))
  {
    int attacker_level =
        CLASS_LEVEL(attacker, CLASS_BERSERKER) + CLASS_LEVEL(attacker, CLASS_ROGUE);
    int ch_level = CLASS_LEVEL(ch, CLASS_BERSERKER) + CLASS_LEVEL(ch, CLASS_ROGUE);

    /* 4 or more levels of berserker or rogue will trump imp. uncanny dodge*/
    if (attacker_level >= (ch_level + 4))
      return TRUE;

    return FALSE; /* uncanny dodge WILL help */
  }

  return FALSE; /* default */
}
int get_initiative_modifier(struct char_data *ch)
{
  int initiative = 0;

  initiative += GET_DEX_BONUS(ch) + 4 * HAS_FEAT(ch, FEAT_IMPROVED_INITIATIVE);
  if (!IS_NPC(ch) && ch->player_specials)
    initiative += oracle_curse_initiative_modifier(ch->player_specials->saved.oracle_curse,
                                                  CLASS_LEVEL(ch, CLASS_ORACLE));
  if (!IS_NPC(ch) && ch->player_specials)
    initiative += oracle_war_sight_bonus(ch->player_specials->saved.oracle_mystery,
                                       CLASS_LEVEL(ch, CLASS_ORACLE),
                                       ch->player_specials->saved.oracle_revelations,
                                       ORACLE_MAX_REVELATIONS);
  if (epic_feat_rank(ch, FEAT_SUPERIOR_INITIATIVE)) initiative += 4;
  initiative += 2 * HAS_FEAT(ch, FEAT_IMPROVED_REACTION);
  initiative += GET_WIS_BONUS(ch) * HAS_FEAT(ch, FEAT_CUNNING_INITIATIVE);
  initiative += GET_INITIATIVE_MOD(ch);
  initiative += HAS_FEAT(ch, FEAT_HEROIC_INITIATIVE) ? 4 : 0;

  /* Tactical Fighter perk: Improved Initiative I */
  initiative += 2 * get_perk_rank(ch, PERK_FIGHTER_IMPROVED_INITIATIVE_1, CLASS_WARRIOR);

  /* Inquisitor Favored Terrain: +2 initiative in favored terrain */
  if (is_inquisitor_in_favored_terrain(ch))
    initiative += 2;

  /* Inquisitor Master Tactician: +2 to initiative */
  if (!IS_NPC(ch) && has_inquisitor_master_tactician(ch))
    initiative += 2;

  return initiative + religion_blessing_value(ch, CHURCH_INIT);
}

int roll_initiative(struct char_data *ch)
{
  int initiative = 0;

  initiative = d20(ch) + get_initiative_modifier(ch);

  // Autosearch penalty: automatically lose initiative checks
  if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTOSEARCH))
    initiative = -1;

  return initiative;
}

/* this function will go through all the tests for modifying
 * a given ch's AC under the circumstances of being attacked
 * by 'attacker' (protection from alignment (evil/good), has dexterity bonus,
 * favored enemy) */
static int compute_armor_class_with_decoy(struct char_data *attacker, struct char_data *ch,
                                          int is_touch, int mode, bool decoy, bool weapon_attack)
{
  /* hack to translate old D&D to 3.5 Edition
   * Modified 09/09/2014 : Ornir
   * Changed this to use the AC as-is.  AC has been modified on gear. */
  int armorclass = 0, eq_armoring = 0, temp = GET_AC(ch),
      ac_penalty = 0; /* we keep track of all AC penalties */
  int i = 0, bonuses[NUM_BONUS_TYPES];
  struct affected_type *affections = NULL, *next = NULL;

  legendary_foundations_refresh(ch);

  /* Initialize bonuse-types to 0 */
  for (i = 0; i < NUM_BONUS_TYPES; i++)
    bonuses[i] = 0;

  /* base AC */
  armorclass = 10;

  /* REMINDER:  We are still working with a 100 AC stock system with this
   beginning chunk of code */

  /* philosophical question, what is GET_AC()?
     So unless I am missing something, GET_AC() will include ALL your worn
     gear and all the bonuses you have via spells (affections structures).

     So we have to extract these aff values separately and make sure they are applying
     respective bonuses to the right bonus-types
   *note:  base armor class of stock code system is a system of 100 vs 10 of pathfinder */
  for (affections = ch->affected; affections; affections = next)
  {
    next = affections->next;

    if (affections->location == APPLY_AC_NEW)
    {
      bonuses[affections->bonus_type] += affections->modifier;
      /* temp is just our GET_AC(), so remember 10 factor */
      temp -= (affections->modifier * 10);
    }
    /* divide by 10 since old AC system */
    if (affections->location == APPLY_AC)
    {
      bonuses[affections->bonus_type] += (affections->modifier / 10);
      temp -= affections->modifier;
    }
  }

  /* now that affections have been extracted from AC, all that is left is
     armoring (helm, body, leggings, sleeves) and shield */

  /* under certain circumstances, like using your shield to attack, you will
     lose your AC bonus from your shield while recovering from that attack */
  if (GET_EQ(ch, WEAR_SHIELD))
  {
    temp -= apply_ac(ch, WEAR_SHIELD); /*factor 10*/
    /* recovering from shield use in attack, don't add shield bonus! */
    if (char_has_mud_event(ch, eSHIELD_RECOVERY))
    {
    }
    else
    { /* okay to add shield bonus to shield, remember factor 10 */
      bonuses[BONUS_TYPE_SHIELD] += (apply_ac(ch, WEAR_SHIELD) / 10);
    }
    if (teamwork_using_shield(ch, FEAT_SHIELD_WALL))
      bonuses[BONUS_TYPE_SHIELD] += teamwork_using_shield(ch, FEAT_SHIELD_WALL);
    /* Shield Mastery perks bonus */
    if (has_perk(ch, PERK_FIGHTER_SHIELD_MASTERY_1))
      bonuses[BONUS_TYPE_SHIELD] += 2;
    if (has_perk(ch, PERK_FIGHTER_SHIELD_MASTERY_2))
      bonuses[BONUS_TYPE_SHIELD] += 2;
  }

  bonuses[BONUS_TYPE_SHIELD] += get_shield_ally_bonus(ch);

  /* that should be it, just base armoring should be left, assign away! */
  eq_armoring = ((temp - 100) / 10);

  /* END REMINDER: From now on, we should be finished working with the stock
     100 AC system of stock code */

  /* here is our TODO list:
     1)  handling armor-affecting spells?
     2)  calculate equipped armor separately?
   */

  /**********/
  /* bonus types */

  /* bonus type racial */
  if (GET_RACE(ch) == RACE_ARCANA_GOLEM)
  {
    bonuses[BONUS_TYPE_RACIAL] -= 2;
    ac_penalty -= 2;
  }
  /**/

  /* bonus type natural-armor */
  /* arcana golem */
  if (char_has_mud_event(ch, eSPELLBATTLE) && SPELLBATTLE(ch) > 0)
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += SPELLBATTLE(ch);
  }
  if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_ARMOR_SKIN))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += HAS_FEAT(ch, FEAT_ARMOR_SKIN);
  }
  if (HAS_FEAT(ch, FEAT_MINOTAUR_TOUGH_HIDE))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 1;
  }
  /* dragon disciple natural armor increase (+1 per rank, gained at levels 1/4/7) */
  if (HAS_FEAT(ch, FEAT_NATURAL_ARMOR_INCREASE))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += HAS_FEAT(ch, FEAT_NATURAL_ARMOR_INCREASE);
  }
  if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_DRACONIC_HERITAGE_DRAGON_RESISTANCES))
  {
    /* Blood of Dragons: dragon disciple levels stack with sorcerer levels for
       draconic bloodline powers. */
    int draconic_level = get_effective_draconic_bloodline_level(ch);
    bonuses[BONUS_TYPE_NATURALARMOR] += (draconic_level >= 15 ? 4 : (draconic_level >= 9 ? 2 : 1));
  }
  // vampires
  if (HAS_FEAT(ch, FEAT_VAMPIRE_NATURAL_ARMOR) && CAN_USE_VAMPIRE_ABILITY(ch))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 6;
  }
  if (HAS_FEAT(ch, FEAT_AURAK_SCALES))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 6;
  }
  else if (HAS_FEAT(ch, FEAT_SIVAK_SCALES))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 3;
  }
  else if (HAS_FEAT(ch, FEAT_BAAZ_DRACONIAN_SCALES))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 1;
  }
  else if (HAS_FEAT(ch, FEAT_KAPAK_DRACONIAN_SCALES))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 2;
  }
  else if (HAS_FEAT(ch, FEAT_BOZAK_DRACONIAN_SCALES))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 2;
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_IMPROVED_NATURAL_ARMOR))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += HAS_EVOLUTION(ch, EVOLUTION_IMPROVED_NATURAL_ARMOR) * 2;
  }
  /* Elemental Embodiment (Earth) - +2 natural AC */
  if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
      GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 4)
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 2;
  }
  if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_EIDOLON) && AFF_FLAGGED(ch, AFF_CHARM) && ch->master &&
      HAS_REAL_FEAT(ch->master, FEAT_GRAND_EIDOLON))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 2;
  }
  if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_EIDOLON) && AFF_FLAGGED(ch, AFF_CHARM) && ch->master &&
      HAS_REAL_FEAT(ch->master, FEAT_EPIC_EIDOLON))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 4;
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_HUGE))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 5;
  }
  else if (HAS_EVOLUTION(ch, EVOLUTION_LARGE))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 2;
  }
  if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_EIDOLON))
  {
    bonuses[BONUS_TYPE_NATURALARMOR] += 2;
  }

  /* Druid natural armor bonus from Nature's Warrior perks */
  if (!IS_NPC(ch) && IS_WILDSHAPED(ch))
  {
    int druid_natural_armor = get_druid_natural_armor_bonus(ch);
    if (druid_natural_armor > 0)
    {
      bonuses[BONUS_TYPE_NATURALARMOR] += druid_natural_armor;
    }

    /* Elemental wild shape armor bonus */
    int druid_elemental_armor = get_druid_elemental_armor_bonus(ch);
    if (druid_elemental_armor > 0)
    {
      bonuses[BONUS_TYPE_NATURALARMOR] += druid_elemental_armor;
    }
  }

  /* Berserker Thick Skin natural armor bonus */
  if (!IS_NPC(ch))
  {
    int thick_skin_bonus = get_berserker_thick_skin_bonus(ch);
    if (thick_skin_bonus > 0)
    {
      bonuses[BONUS_TYPE_NATURALARMOR] += thick_skin_bonus;
    }
  }
  /**/

  /* bonus type armor */
  /* This is our equipped gear */
  if (!IS_WILDSHAPED(ch) || IS_MORPHED(ch))
    bonuses[BONUS_TYPE_ARMOR] += eq_armoring;

  /* ...Trelux carapace is not effective vs touch attacks! */
  if (GET_RACE(ch) == RACE_TRELUX)
  {
    bonuses[BONUS_TYPE_ARMOR] += GET_LEVEL(ch) / 3;
  }
  /* Warlock Armor of Shadows invocation */
  if (!IS_NPC(ch))
  {
    int armor_of_shadows = get_warlock_armor_of_shadows_bonus(ch);
    if (armor_of_shadows > 0)
    {
      bonuses[BONUS_TYPE_ARMOR] += armor_of_shadows;
    }
  }

  bonuses[BONUS_TYPE_ARMOR] += get_perk_ac_bonus(ch);

  /**/

  /* bonus type shield (usually equipment) */
  if (!is_touch && !IS_NPC(ch) && GET_EQ(ch, WEAR_SHIELD) && GET_SKILL(ch, SKILL_SHIELD_SPECIALIST))
  {
    bonuses[BONUS_TYPE_SHIELD] += 2;
  }
  if (!is_touch && !IS_NPC(ch) && GET_EQ(ch, WEAR_SHIELD) && HAS_FEAT(ch, FEAT_ARMOR_MASTERY_2))
  {
    bonuses[BONUS_TYPE_SHIELD] += 2;
  }
  /**/

  /* bonus type deflection */
  /* two weapon defense */
  if (is_using_double_weapon(ch) && HAS_FEAT(ch, FEAT_TWO_WEAPON_DEFENSE))
  {
    bonuses[BONUS_TYPE_SHIELD]++;
  }
  else if (!IS_NPC(ch) && GET_EQ(ch, WEAR_WIELD_OFFHAND) && HAS_FEAT(ch, FEAT_TWO_WEAPON_DEFENSE))
  {
    bonuses[BONUS_TYPE_SHIELD]++;
  }
  // double weapons
  if (is_using_double_weapon(ch) && HAS_FEAT(ch, FEAT_DOUBLE_WEAPON_DEFENSE))
  {
    bonuses[BONUS_TYPE_SHIELD]++;
  }

  if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_WEAPON_MASTERY) &&
      (GET_EQ(ch, WEAR_WIELD_1) || GET_EQ(ch, WEAR_WIELD_OFFHAND || GET_EQ(ch, WEAR_WIELD_2H))))
  {
    bonuses[BONUS_TYPE_DEFLECTION] += 2;
  }

  if (AFF_FLAGGED(ch, AFF_TOTAL_DEFENSE) && HAS_FEAT(ch, FEAT_ELABORATE_PARRY))
  {
    bonuses[BONUS_TYPE_DEFLECTION] += CLASS_LEVEL(ch, CLASS_DUELIST) / 2;
  }

  if (attacker)
  {
    if (AFF_FLAGGED(ch, AFF_PROTECT_GOOD) && IS_GOOD(attacker))
    {
      bonuses[BONUS_TYPE_DEFLECTION] += 2;
    }
    if (AFF_FLAGGED(ch, AFF_PROTECT_EVIL) && IS_EVIL(attacker))
    {
      bonuses[BONUS_TYPE_DEFLECTION] += 2;
    }
  }
  /**/

  /* bonus type enhancement (equipment) */

  // This code is replaced by the next portion of code that goes over each armor piece.
  /* bonuses[BONUS_TYPE_ENHANCEMENT] += compute_gear_enhancement_bonus(ch); */

  int ac_bonus = 0;
  struct obj_data *ac_piece = NULL;

  if ((ac_piece = GET_EQ(ch, WEAR_BODY)) != NULL)
  {
    switch (GET_OBJ_MATERIAL(ac_piece))
    {
    case MATERIAL_ADAMANTINE:
    case MATERIAL_MITHRIL:
    case MATERIAL_DRAGONHIDE:
    case MATERIAL_DRAGONSCALE:
    case MATERIAL_DRAGONBONE:
    case MATERIAL_DIAMOND:
    case MATERIAL_DARKWOOD:
      ac_bonus++;
      break;
    }
    ac_bonus += MAX(GET_OBJ_VAL(ac_piece, 4),
                    get_char_affect_modifier(ch, SPELL_MAGIC_VESTMENT, APPLY_SPECIAL));
  }
  if ((ac_piece = GET_EQ(ch, WEAR_HEAD)) != NULL)
  {
    switch (GET_OBJ_MATERIAL(ac_piece))
    {
    case MATERIAL_ADAMANTINE:
    case MATERIAL_MITHRIL:
    case MATERIAL_DRAGONHIDE:
    case MATERIAL_DRAGONSCALE:
    case MATERIAL_DRAGONBONE:
    case MATERIAL_DIAMOND:
    case MATERIAL_DARKWOOD:
      ac_bonus++;
      break;
    }
    ac_bonus += MAX(GET_OBJ_VAL(ac_piece, 4),
                    get_char_affect_modifier(ch, SPELL_MAGIC_VESTMENT, APPLY_SPECIAL));
  }
  if ((ac_piece = GET_EQ(ch, WEAR_ARMS)) != NULL)
  {
    switch (GET_OBJ_MATERIAL(ac_piece))
    {
    case MATERIAL_ADAMANTINE:
    case MATERIAL_MITHRIL:
    case MATERIAL_DRAGONHIDE:
    case MATERIAL_DRAGONSCALE:
    case MATERIAL_DRAGONBONE:
    case MATERIAL_DIAMOND:
    case MATERIAL_DARKWOOD:
      ac_bonus++;
      break;
    }
    ac_bonus += MAX(GET_OBJ_VAL(ac_piece, 4),
                    get_char_affect_modifier(ch, SPELL_MAGIC_VESTMENT, APPLY_SPECIAL));
  }
  if ((ac_piece = GET_EQ(ch, WEAR_LEGS)) != NULL)
  {
    switch (GET_OBJ_MATERIAL(ac_piece))
    {
    case MATERIAL_ADAMANTINE:
    case MATERIAL_MITHRIL:
    case MATERIAL_DRAGONHIDE:
    case MATERIAL_DRAGONSCALE:
    case MATERIAL_DRAGONBONE:
    case MATERIAL_DIAMOND:
    case MATERIAL_DARKWOOD:
      ac_bonus++;
      break;
    }
    ac_bonus += MAX(GET_OBJ_VAL(ac_piece, 4),
                    get_char_affect_modifier(ch, SPELL_MAGIC_VESTMENT, APPLY_SPECIAL));
  }

  // important! We're dividing the total bonuses from body, head, arms and legs by 4.  Then we add shield at the end.
  ac_bonus /= 4;

  if ((ac_piece = GET_EQ(ch, WEAR_SHIELD)) != NULL)
  {
    switch (GET_OBJ_MATERIAL(ac_piece))
    {
    case MATERIAL_ADAMANTINE:
    case MATERIAL_MITHRIL:
    case MATERIAL_DRAGONHIDE:
    case MATERIAL_DRAGONSCALE:
    case MATERIAL_DRAGONBONE:
    case MATERIAL_DIAMOND:
    case MATERIAL_DARKWOOD:
      ac_bonus++;
      break;
    }
    ac_bonus += MAX(GET_OBJ_VAL(ac_piece, 4),
                    get_char_affect_modifier(ch, SPELL_MAGIC_VESTMENT, APPLY_SPECIAL));
  }

  if (GET_EQ(ch, WEAR_BODY))
  {
    if (GET_EQ(ch, WEAR_BODY)->tinker_bonus)
      ac_bonus += GET_EQ(ch, WEAR_BODY)->tinker_bonus;
  }

  bonuses[BONUS_TYPE_ENHANCEMENT] = MAX(0, ac_bonus);

  // End of new armor piece code
  // replaces bonuses[BONUS_TYPE_ENHANCEMENT] += compute_gear_enhancement_bonus(ch); above

  bonuses[BONUS_TYPE_UNIVERSAL] += get_defending_weapon_bonus(ch, false);
  /**/

  /* bonus type dodge */
  /* Determine if the ch loses their dex bonus to armor class. */
  if (has_dex_bonus_to_ac(attacker, ch))
  {
    /* this will include a dex-cap bonus on equipment as well */
    if (ORACLE_HAS_NATURE_REVELATION(ch, ORACLE_NATURE_WHISPERS) &&
        compute_gear_armor_type(ch) <= ARMOR_TYPE_LIGHT)
    {
      int modifier = GET_CHA_BONUS(ch);
      /* Keep the same situational penalties that apply to the Dexterity
       * component, even though the underlying ability is substituted. */
      if (AFF_FLAGGED(ch, AFF_GRAPPLED) || AFF_FLAGGED(ch, AFF_ENTANGLED)) modifier -= 2;
      if (AFF_FLAGGED(ch, AFF_PINNED)) modifier = -5;
      bonuses[BONUS_TYPE_DODGE] += MIN(compute_gear_max_dex(ch), modifier);
    }
    else
      bonuses[BONUS_TYPE_DODGE] += GET_DEX_BONUS(ch);
    if (decoy)
      bonuses[BONUS_TYPE_DODGE] += legendary_signature_dodge(ch, false);

    if ((get_speed(ch, false) - 10) > get_speed(attacker, false))
    {
      bonuses[BONUS_TYPE_DODGE] += 1;
    }

    if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_LUCK_OF_HEROES))
    {
      bonuses[BONUS_TYPE_DODGE] += 1;
    }

    if (attacker && (GET_HIT(attacker) * 2) < GET_MAX_HIT(attacker) && !IS_NPC(ch) &&
        HAS_FEAT(ch, FEAT_ASTRAL_MAJESTY))
    {
      bonuses[BONUS_TYPE_DODGE] += 1;
    }

    if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_DODGE))
    {
      bonuses[BONUS_TYPE_DODGE] += 1;
    }

    if (!IS_NPC(ch) && has_loremaster_secret(ch, LOREMASTER_SECRET_DODGE_TRICK))
    {
      bonuses[BONUS_TYPE_DODGE] += 1;
    }

    if (HAS_FEAT(ch, FEAT_TABAXI_FELINE_AGILITY))
    {
      bonuses[BONUS_TYPE_DODGE] += 1;
    }

    if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_LVL_AC_BONUS))
    {
      bonuses[BONUS_TYPE_DODGE] +=
          1 + ((CLASS_LEVEL(ch, CLASS_MONK) + CLASS_LEVEL(ch, CLASS_SACRED_FIST)) / 4);
    }

    if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_AC_BONUS))
    {
      bonuses[BONUS_TYPE_DODGE] += HAS_FEAT(ch, FEAT_AC_BONUS);
    }

    /* acrobatics offers no benefit if you are wearing heavier than light-armor */
    if (!IS_NPC(ch) && GET_ABILITY(ch, ABILITY_ACROBATICS) &&
        compute_gear_armor_type(ch) <= ARMOR_TYPE_LIGHT)
    { // caps at 5
      bonuses[BONUS_TYPE_DODGE] += MIN(5, (int)(compute_ability(ch, ABILITY_ACROBATICS) / 7));
    }

    /* Shadow Scout perk: Acrobatics I & II - dodge bonus */
    if (!IS_NPC(ch))
      bonuses[BONUS_TYPE_DODGE] += get_perk_acrobatics_ac_bonus(ch);

    /* Monk Acrobatic Defense perk: +1 dodge AC */
    if (!IS_NPC(ch))
      bonuses[BONUS_TYPE_DODGE] += get_monk_acrobatic_defense_ac(ch);

    /* Cleric Battle Cleric perk: Armor of Faith I & II - dodge bonus */
    if (!IS_NPC(ch))
      bonuses[BONUS_TYPE_DODGE] += get_cleric_armor_of_faith_bonus(ch);

    /* Wizard Controller perk: Defensive Casting - +4 dodge AC for 1 round after casting */
    if (!IS_NPC(ch))
      bonuses[BONUS_TYPE_DODGE] += get_defensive_casting_ac_bonus(ch);

    /* Berserker Primal Warrior perk: Uncanny Dodge Mastery - +3 dodge AC */
    if (!IS_NPC(ch))
      bonuses[BONUS_TYPE_DODGE] += get_berserker_uncanny_dodge_ac_bonus(ch);

    /* Ranger Wilderness Warrior: Tempest - dodge AC bonus when dual wielding */
    if (!IS_NPC(ch) && is_dual_wielding(ch))
      bonuses[BONUS_TYPE_DODGE] += get_ranger_tempest_ac(ch);

    /* Summoner's Bond: +1 dodge AC while fighting alongside a summoned creature */
    if (!IS_NPC(ch) && attacker && has_summoner_summoners_bond(ch))
    {
      struct follow_type *f = NULL;
      for (f = ch->followers; f; f = f->next)
      {
        if (IS_NPC(f->follower) && AFF_FLAGGED(f->follower, AFF_CHARM) &&
            is_summon_creature_mob(GET_MOB_VNUM(f->follower)) && FIGHTING(f->follower) == attacker)
        {
          bonuses[BONUS_TYPE_DODGE] += 1;
          break;
        }
      }
    }

    /* Paladin Knight of the Chalice perk: Sacred Defender - +1 AC per rank when using weapon and shield */
    if (!IS_NPC(ch))
      bonuses[BONUS_TYPE_SHIELD] += get_paladin_sacred_defender_ac_bonus(ch);

    /* Paladin Sacred Defender perk: Shield of Faith - +1 deflection AC per rank */
    if (!IS_NPC(ch))
      bonuses[BONUS_TYPE_DEFLECTION] += get_paladin_shield_of_faith_ac_bonus(ch);

    /* Paladin Sacred Defender perk: Shield Guardian - +2 AC from grouped paladin with shield */
    if (!IS_NPC(ch) && GROUP(ch))
    {
      struct group_data *group = GROUP(ch);
      struct char_data *k = NULL;
      struct iterator_data it;

      /* Check if any group member in the same room has Shield Guardian and is wielding a shield */
      for (k = (struct char_data *)merge_iterator(&it, group->members); k != NULL;
           k = (struct char_data *)next_in_list(&it))
      {
        if (k != ch && IN_ROOM(k) == IN_ROOM(ch) && !IS_NPC(k) && has_paladin_shield_guardian(k))
        {
          /* Check if they're wielding a shield */
          struct obj_data *shield = GET_EQ(k, WEAR_SHIELD);
          if (shield && GET_OBJ_TYPE(shield) == ITEM_ARMOR)
          {
            bonuses[BONUS_TYPE_SHIELD] += 2;
            break; /* Only one shield guardian bonus */
          }
        }
      }
    }

    /* Bard Spellsinger: Protective Chorus - +2 dodge AC for allies in song */
    if (!IS_NPC(ch))
    {
      bonuses[BONUS_TYPE_DODGE] += get_bard_protective_chorus_ac_bonus(ch);
    }

    /* Bard Warchanter: Steel Serenade - +2 natural AC while performing */
    if (!IS_NPC(ch))
    {
      bonuses[BONUS_TYPE_NATURALARMOR] += get_bard_steel_serenade_ac_bonus(ch);
    }

    /* Bard Warchanter: Warchanter's Dominance - +1 AC while performing (capstone) */
    if (!IS_NPC(ch))
    {
      bonuses[BONUS_TYPE_NATURALARMOR] += get_bard_warchanters_dominance_ac_bonus(ch);
    }

    /* Bard Swashbuckler: Fencer's Footwork I - +1 Dodge AC per rank while wielding finesse/single weapon */
    if (!IS_NPC(ch))
    {
      bonuses[BONUS_TYPE_DODGE] += get_bard_fencers_footwork_ac_bonus(ch);
    }

    /* Bard Swashbuckler: Fencer's Footwork II - Additional +1 Dodge AC per rank while wielding finesse/single weapon */
    if (!IS_NPC(ch))
    {
      bonuses[BONUS_TYPE_DODGE] += get_bard_fencers_footwork_ii_ac_bonus(ch);
    }

    /* Bard Swashbuckler: Flourish - +2 AC while active */
    if (!IS_NPC(ch))
    {
      bonuses[BONUS_TYPE_DODGE] += get_bard_flourish_ac_bonus(ch);
    }

    /* Bard Swashbuckler: Agile Disengage - +4 AC for 3 rounds after failed flee */
    if (!IS_NPC(ch))
    {
      bonuses[BONUS_TYPE_DODGE] += get_bard_agile_disengage_ac_bonus(ch);
    }

    /* Bard Swashbuckler: Supreme Style - +2 dodge AC (Tier 4 Capstone) */
    if (!IS_NPC(ch))
    {
      bonuses[BONUS_TYPE_DODGE] += get_bard_supreme_style_ac_bonus(ch);
    }

    /* Inquisitor Favored Enemy Enhancement - AC bonus against attacks from chosen creature types */
    if (attacker && !IS_NPC(ch))
    {
      int favored_enemy_ac = get_inquisitor_favored_enemy_ac_bonus(ch, attacker);
      if (favored_enemy_ac > 0)
      {
        bonuses[BONUS_TYPE_DODGE] += favored_enemy_ac;
      }
    }

    /* Monk weapon AC bonus - One With Wood and Stone perk */
    if (!IS_NPC(ch))
    {
      struct obj_data *wielded = GET_EQ(ch, WEAR_WIELD_1);
      if (!wielded)
        wielded = GET_EQ(ch, WEAR_WIELD_2H);
      if (!wielded)
        wielded = GET_EQ(ch, WEAR_WIELD_OFFHAND);

      if (wielded)
      {
        int monk_weapon_bonus = get_monk_weapon_ac_bonus(ch, wielded);
        if (monk_weapon_bonus > 0)
          bonuses[BONUS_TYPE_DODGE] += monk_weapon_bonus;
      }
    }

    /* this feat requires light armor and no shield */
    if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_CANNY_DEFENSE) && HAS_FREE_HAND(ch) &&
        compute_gear_armor_type(ch) <= ARMOR_TYPE_LIGHT)
    {
      bonuses[BONUS_TYPE_DODGE] += MAX(0, GET_INT_BONUS(ch));
    }

    if (AFF_FLAGGED(ch, AFF_EXPERTISE) && !IS_CASTING(ch))
    {
      bonuses[BONUS_TYPE_DODGE] += COMBAT_MODE_VALUE(ch);
    }

    /* Elemental Embodiment (Air) - +2 dodge AC */
    if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
        GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 3)
    {
      bonuses[BONUS_TYPE_DODGE] += 2;
    }
  }
  /**/

  /* bonus type circumstance */

  if (has_teamwork_feat(ch, FEAT_BACK_TO_BACK) && is_flanked(attacker, ch))
    bonuses[BONUS_TYPE_CIRCUMSTANCE] = MAX(bonuses[BONUS_TYPE_CIRCUMSTANCE], 2);

  switch (GET_POS(ch))
  { // position penalty
  case POS_RECLINING:
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 3;
    ac_penalty -= 3;
    break;
  case POS_SITTING:
  case POS_RESTING:
  case POS_STUNNED:
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 2;
    ac_penalty -= 2;
    break;
  case POS_SLEEPING:
  case POS_INCAP:
  case POS_MORTALLYW:
  case POS_DEAD:
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 20;
    ac_penalty -= 20;
    break;
  case POS_FIGHTING:
  case POS_STANDING:
  default:
    break;
  }

  if (char_has_mud_event(ch, eSTUNNED))
  { /* POS_STUNNED below in case statement */
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 2;
    ac_penalty -= 2;
  }

  if (AFF_FLAGGED(ch, AFF_FATIGUED))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 2;
    ac_penalty -= 2;
  }

  /* current implementation of taunt */
  if (char_has_mud_event(ch, eTAUNTED))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 6;
    ac_penalty -= 6;
  }

  if (ch && AFF_FLAGGED(ch, AFF_POISON))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 2;
  }
  /**/

  /* bonus type size (should not stack) */
  bonuses[BONUS_TYPE_SIZE] += size_modifiers_inverse[GET_SIZE(ch)];
  if (attacker)
  { /* racial bonus vs. larger opponents */
    if ((GET_RACE(ch) == RACE_DWARF || GET_RACE(ch) == RACE_CRYSTAL_DWARF ||
         GET_RACE(ch) == RACE_GNOME || GET_RACE(ch) == RACE_DUERGAR ||
         GET_RACE(ch) == RACE_HALFLING) &&
        GET_SIZE(attacker) > GET_SIZE(ch))
    {
      bonuses[BONUS_TYPE_SIZE] += 4;
    }
  }
  if (bonuses[BONUS_TYPE_SIZE] < 0)
    ac_penalty -= bonuses[BONUS_TYPE_SIZE];
  /**/

  /* bonus type undefined */
  /* stalwart warrior - warrior feat */
  if (HAS_FEAT(ch, FEAT_STALWART_WARRIOR))
  {
    bonuses[BONUS_TYPE_ARMOR] += (CLASS_LEVEL(ch, CLASS_WARRIOR) / 4);
  }
  /* favored enemy */
  if (attacker && attacker != ch && !IS_NPC(ch) && CLASS_LEVEL(ch, CLASS_RANGER))
  {
    // checking if we have humanoid favored enemies for PC victims
    if (!IS_NPC(attacker) && IS_FAV_ENEMY_OF(ch, RACE_TYPE_HUMANOID))
    {
      bonuses[BONUS_TYPE_MORALE] += (CLASS_LEVEL(ch, CLASS_RANGER) / 5) + 2;
    }
    else if (IS_NPC(attacker) && IS_FAV_ENEMY_OF(ch, GET_RACE(attacker)))
    {
      bonuses[BONUS_TYPE_MORALE] += (CLASS_LEVEL(ch, CLASS_RANGER) / 5) + 2;
    }
    /* Note: Favored Enemy Mastery damage bonus is applied in compute_damage_bonus() */
  }

  // dragon rider united we stand: dragon portion
  if (IS_NPC(ch) && is_dragon_rider_mount(ch) && RIDDEN_BY(ch) &&
      is_riding_dragon_mount(RIDDEN_BY(ch)) && HAS_FEAT(RIDDEN_BY(ch), FEAT_UNITED_WE_STAND))
    bonuses[BONUS_TYPE_MORALE] += 2;
  // dragon rider united we stand: player portion
  if (!IS_NPC(ch) && is_riding_dragon_mount(ch) && HAS_FEAT(ch, FEAT_UNITED_WE_STAND))
    bonuses[BONUS_TYPE_MORALE] += 2;

  if (!IS_NPC(ch) && HAS_DRAGON_BOND_ABIL(ch, 3, DRAGON_BOND_KIN))
    bonuses[BONUS_TYPE_MORALE] += 2;

  if (HAS_FEAT(ch, FEAT_BG_SAILOR) && IN_WATER(ch))
  {
    bonuses[BONUS_TYPE_MORALE] += 1;
  }

  if (HAS_FEAT(ch, FEAT_BG_URCHIN) && is_in_hometown(ch))
  {
    bonuses[BONUS_TYPE_COMPETENCE] += 1;
  }

  if (is_grouped_with_soldier(ch))
    bonuses[BONUS_TYPE_MORALE] += 1;

  /* Inquisitor Telepathic Bond: +1 AC if party member has it */
  if (!IS_NPC(ch))
  {
    int tele_bonus = get_inquisitor_telepathic_bond_bonus(ch);
    if (tele_bonus > 0)
    {
      bonuses[BONUS_TYPE_MORALE] += tele_bonus;
    }
  }

  /* These bonuses to AC apply even against touch attacks or when the monk is
   * flat-footed. She loses these bonuses when she is immobilized or helpless,
   * when she wears any armor, when she carries a shield, or when she carries
   * a medium or heavy load. */
  if (MONK_TYPE(ch) && monk_gear_ok(ch))
  {
    bonuses[BONUS_TYPE_DODGE] += GET_WIS_BONUS(ch);

    if (MONK_TYPE(ch) >= 4)
    {
      bonuses[BONUS_TYPE_DODGE]++;
    }
    if (MONK_TYPE(ch) >= 8)
    {
      bonuses[BONUS_TYPE_DODGE]++;
    }
    if (MONK_TYPE(ch) >= 12)
    {
      bonuses[BONUS_TYPE_DODGE]++;
    }
    if (MONK_TYPE(ch) >= 16)
    {
      bonuses[BONUS_TYPE_DODGE]++;
    }
    if (MONK_TYPE(ch) >= 20)
    {
      bonuses[BONUS_TYPE_DODGE]++;
    }
    if (MONK_TYPE(ch) >= 24)
    {
      bonuses[BONUS_TYPE_DODGE]++;
    }
    if (MONK_TYPE(ch) >= 28)
    {
      bonuses[BONUS_TYPE_DODGE]++;
    }
  }
  /**/

  if (attacker && has_teamwork_feat(ch, FEAT_DUCK_AND_COVER) &&
      teamwork_using_shield(ch, FEAT_DUCK_AND_COVER) && is_using_ranged_weapon(attacker, TRUE))
    bonuses[BONUS_TYPE_INSIGHT] += 2;

  if (has_one_thought(ch))
    bonuses[BONUS_TYPE_INSIGHT] += 1;

  if (has_teamwork_feat(ch, FEAT_PHALANX_FIGHTER) && attacker)
  {
    if (IS_EVIL(ch) && !IS_EVIL(attacker))
      bonuses[BONUS_TYPE_PROFANE] =
          MAX(bonuses[BONUS_TYPE_PROFANE], has_teamwork_feat(ch, FEAT_PHALANX_FIGHTER));
    else if (!IS_EVIL(ch) && IS_EVIL(attacker))
      bonuses[BONUS_TYPE_SACRED] =
          MAX(bonuses[BONUS_TYPE_SACRED], has_teamwork_feat(ch, FEAT_PHALANX_FIGHTER));
  }

  if (is_judgement_possible(ch, attacker, INQ_JUDGEMENT_PROTECTION))
    bonuses[judgement_bonus_type(ch)] =
        MAX(bonuses[judgement_bonus_type(ch)], get_judgement_bonus(ch, INQ_JUDGEMENT_PROTECTION));

  // Sacred Bonus
  if (attacker && IS_UNDEAD(attacker) && affected_by_spell(ch, SPELL_VEIL_OF_POSITIVE_ENERGY))
    bonuses[BONUS_TYPE_SACRED] = MAX(bonuses[BONUS_TYPE_SACRED], 2);

  bonuses[BONUS_TYPE_DEFLECTION] = MAX(bonuses[BONUS_TYPE_DEFLECTION], religion_blessing_value(ch, CHURCH_AC));
  bonuses[BONUS_TYPE_DEFLECTION] =
      legendary_foundation_deflection(ch, bonuses[BONUS_TYPE_DEFLECTION]);

  if (HAS_FEAT(ch, FEAT_FATED) &&
      (AFF_FLAGGED(ch, AFF_FLAT_FOOTED) || !AWAKE(ch) || (attacker && !CAN_SEE(ch, attacker))))
    bonuses[BONUS_TYPE_LUCK] = MAX(bonuses[BONUS_TYPE_LUCK], bloodline_fated_bonus(ch));

  /* This context denotes a real physical weapon attack, not a ray or maneuver. */
  if (weapon_attack) bonuses[BONUS_TYPE_CIRCUMSTANCE] += class_guard_ac(ch);

  bonuses[BONUS_TYPE_CIRCUMSTANCE] += final_batch_bonus(ch, APPLY_AC_NEW) -
    (final_batch_fervor(ch, FERVOR_DEFENSE) ? 2 : 0);
  if (final_batch_fervor(ch, FERVOR_DEFENSE) && has_dex_bonus_to_ac(attacker, ch))
    bonuses[BONUS_TYPE_DODGE] += 2;

  if (ORACLE_HAS_BATTLE_REVELATION(ch, ORACLE_BATTLE_IRON_SKIN))
  {
    int level = CLASS_LEVEL(ch, CLASS_ORACLE);
    bonuses[BONUS_TYPE_NATURALARMOR] = MAX(bonuses[BONUS_TYPE_NATURALARMOR],
                                           level >= 15 ? 3 : level >= 7 ? 2 : 1);
  }
  for(i=0;i<NUM_BONUS_TYPES;++i)
    bonuses[i]=epic_destiny_merge_ac(ch,i,bonuses[i],has_dex_bonus_to_ac(attacker,ch));

  /* Coat of Many Stars is an ordinary, nonstacking armor bonus. */
  if (!is_touch && ch->char_specials.oracle_heavens_coat_until > time(NULL) &&
      ORACLE_HAS_HEAVENS_REVELATION(ch, ORACLE_HEAVENS_COAT))
    bonuses[BONUS_TYPE_ARMOR] = MAX(bonuses[BONUS_TYPE_ARMOR], CLASS_LEVEL(ch, CLASS_ORACLE) >= 11 ? 4 : 2);

  if (!is_touch && ch->char_specials.oracle_stone_armor_until > time(NULL) &&
      ORACLE_HAS_STONE_REVELATION(ch, ORACLE_STONE_ARMOR))
    bonuses[BONUS_TYPE_ARMOR] = MAX(bonuses[BONUS_TYPE_ARMOR], CLASS_LEVEL(ch, CLASS_ORACLE) >= 11 ? 4 : 2);

  /* Bone Armor is explicitly additive to worn and magical armor. */
  if (!is_touch && ch->char_specials.oracle_bone_armor_until > time(NULL) &&
      ORACLE_HAS_BONES_REVELATION(ch, ORACLE_BONES_ARMOR))
    bonuses[BONUS_TYPE_ARMOR] += CLASS_LEVEL(ch, CLASS_ORACLE) >= 11 ? 4 : 2;

  /* Add up all the bonuses */
  if (is_touch)
  { /* don't include armor, natural armor, shield */
    for (i = 0; i < NUM_BONUS_TYPES; i++)
    {
      if (i == BONUS_TYPE_NATURALARMOR)
        continue;
      else if (i == BONUS_TYPE_ARMOR)
        continue;
      else if (i == BONUS_TYPE_SHIELD)
        continue;
      else
        armorclass += bonuses[i];
    }
  }

  switch (mode)
  {
  case MODE_ARMOR_CLASS_PENALTIES:
    return ac_penalty;
    break;
  case MODE_ARMOR_CLASS_DISPLAY:

    send_to_char(ch, "Base Armor Class: 10\r\n");

    for (i = 0; i < NUM_BONUS_TYPES; i++)
    {
      if (bonuses[i])
        send_to_char(ch, "%-16s: %d\r\n", bonus_types[i], bonuses[i]);
      armorclass += bonuses[i];
    }

    send_to_char(ch, "%-16s: %d\r\n", "TOTAL", armorclass);
    break;
  case MODE_ARMOR_CLASS_COMBAT_MANEUVER_DEFENSE:
  case MODE_ARMOR_CLASS_NORMAL:
  default:
    if (!is_touch)
      for (i = 0; i < NUM_BONUS_TYPES; i++)
        armorclass += bonuses[i];
    break;
  }

  /* this is the powerful being system */
  if (IS_POWERFUL_BEING(ch))
  {
    armorclass++;

    if (GET_LEVEL(ch) > 30)
      armorclass++;
    if (GET_LEVEL(ch) > 31)
      armorclass++;
    if (GET_LEVEL(ch) > 32)
      armorclass++;
    if (GET_LEVEL(ch) > 33)
      armorclass++;
  }

  /* value for normal mode */
  return MIN(CONFIG_PLAYER_AC_CAP, armorclass) -
         (affected_by_spell(ch, AFFECT_EPIC_MUMMY_DREAD) ? 4 : 0);
}

int compute_armor_class(struct char_data *attacker, struct char_data *ch, int is_touch, int mode)
{
  return compute_armor_class_with_decoy(attacker, ch, is_touch, mode, false, false);
}

// the whole update_pos system probably needs to be rethought -zusuk

static bool monster_regeneration_position(struct char_data *victim)
{
  if (!IS_NPC(victim) || !victim->monster_regeneration ||
      victim->char_specials.monster_regen_suppressed_until>time(NULL) || GET_HIT(victim)>0) return FALSE;
  GET_HIT(victim)=MAX(GET_HIT(victim),-MAX(1,GET_CON(victim))+1);
  change_position(victim,POS_INCAP); return TRUE;
}

static bool monster_ferocity_position(struct char_data *victim)
{
  struct affected_type af;
  if (!IS_NPC(victim) || !victim->monster_ferocity) return FALSE;
  if (GET_HIT(victim)<=-MAX(1,GET_CON(victim))) { change_position(victim,POS_DEAD); return TRUE; }
  if (GET_HIT(victim)<=0)
  {
    if (!affected_by_spell(victim,AFFECT_MONSTER_FEROCITY)) {
      new_affect(&af); af.spell=AFFECT_MONSTER_FEROCITY; af.duration=-1;
      SET_BIT_AR(af.bitvector,AFF_STAGGERED); affect_to_char(victim,&af);
    }
    if (GET_POS(victim)<POS_FIGHTING) change_position(victim,POS_FIGHTING);
    return TRUE;
  }
  if (affected_by_spell(victim,AFFECT_MONSTER_FEROCITY)) affect_from_char(victim,AFFECT_MONSTER_FEROCITY);
  return FALSE;
}

void update_pos_dam(struct char_data *victim)
{
  if (monster_regeneration_position(victim) || monster_ferocity_position(victim)) return;
  if (HAS_FEAT(victim, FEAT_DEATHLESS_FRENZY) && affected_by_spell(victim, SKILL_RAGE))
  {
    if (GET_HIT(victim) <= -121)
      change_position(victim, POS_DEAD);
    else
      return;
  }

  /* Berserker Deathless Frenzy perk - 50% chance to revive to 25% HP when dying while raging */
  if (!IS_NPC(victim) && has_berserker_deathless_frenzy(victim) &&
      affected_by_spell(victim, SKILL_RAGE) && GET_HIT(victim) <= 0 && dice(1, 2) == 1)
  {
    /* Check cooldown (5 minutes = 300 seconds) */
    if (GET_DEATHLESS_FRENZY_TIMER(victim) == 0)
    {
      int heal_amount = GET_MAX_HIT(victim) / 4;
      GET_HIT(victim) = heal_amount;
      GET_DEATHLESS_FRENZY_TIMER(victim) = 300;

      act("\tRYour rage refuses to let you die! You surge back to life!\tn", FALSE, victim, 0, 0,
          TO_CHAR);
      act("\tR$n's rage refuses to let $m die! $e surges back to life!\tn", FALSE, victim, 0, 0,
          TO_ROOM);

      return;
    }
  }

  /* NPCs die at zero HP; the negative-HP incapacitation range is for players. */
  if (GET_HIT(victim) <= -11 || (IS_NPC(victim) && GET_HIT(victim) <= 0))
  {
    if (HAS_REAL_FEAT(victim, FEAT_RELENTLESS_ENDURANCE) && dice(1, 4) == 1)
    {
      act("\tYYou push through with your relentless endurance.\tn", FALSE, victim, 0, 0, TO_CHAR);
      act("$n pushes through with $s relentless endurance.", FALSE, victim, 0, 0, TO_ROOM);
      GET_HIT(victim) = 1;
    }
    if (HAS_REAL_FEAT(victim, FEAT_FIGHT_TO_THE_DEATH) &&
        GET_FIGHT_TO_THE_DEATH_COOLDOWN(victim) == 0)
    {
      act("\tYYou reach deep within and renew your resolve to fight!\tn", FALSE, victim, 0, 0,
          TO_CHAR);
      act("$n reaches deep within and renews $s resolve to fight!", FALSE, victim, 0, 0, TO_ROOM);
      GET_HIT(victim) = MAX(1, GET_MAX_HIT(victim) / 10);
      GET_FIGHT_TO_THE_DEATH_COOLDOWN(victim) = 600; // 10 minutes cooldown
    }
    else if (HAS_REAL_FEAT(victim, FEAT_DIEHARD) && dice(1, 3) == 1)
    {
      act("\tYYour die hard toughness let's you push through.\tn", FALSE, victim, 0, 0, TO_CHAR);
      act("$n's die hard toughness let's $m push through.", FALSE, victim, 0, 0, TO_ROOM);
      GET_HIT(victim) = 1;
    }
    else if (has_perk(victim, PERK_FIGHTER_LAST_STAND) && dice(1, 3) == 1)
    {
      act("\tYYou take your last stand and push through.\tn", FALSE, victim, 0, 0, TO_CHAR);
      act("$n takes $s last stand, allowing $m to push through.", FALSE, victim, 0, 0, TO_ROOM);
      GET_HIT(victim) = 1;
    }
    else if (IS_NPC(victim) && MOB_FLAGGED(victim, MOB_EIDOLON) && victim->master &&
             !IS_NPC(victim->master) && HAS_FEAT(victim->master, FEAT_LIFE_LINK) &&
             GET_HIT(victim->master) > 0 && dice(1, 3) == 1 && is_eidolon_in_room(victim->master))
    {
      act("\tYYour life link with $N let's you push through.\tn", FALSE, victim, 0, victim->master,
          TO_CHAR);
      act("$n's life link with you let's $m push through.", FALSE, victim, 0, victim->master,
          TO_VICT);
      act("$n's life link with $s master let's $m push through.", FALSE, victim, 0, 0, TO_NOTVICT);
      GET_HIT(victim) = 1;
    }
    else if (GET_HIT(victim)<=0 && epic_resilient_bond(victim))
      GET_HIT(victim)=1;
    else
    {
      change_position(victim, POS_DEAD);
    }
  }
  else if (GET_HIT(victim) <= -6)
    change_position(victim, POS_MORTALLYW);
  else if (GET_HIT(victim) <= -3)
    change_position(victim, POS_INCAP);
  else if (GET_HIT(victim) == 0)
    change_position(victim, POS_STUNNED);

  else
  { // hp > 0
    if (GET_POS(victim) < POS_RESTING)
    {
      if (!AWAKE(victim))
      {
        GUI_CMBT_OPEN(victim);
        send_to_char(victim, "\tRYour sleep is disturbed!!\tn  ");
        GUI_CMBT_CLOSE(victim);
      }
      change_position(victim, POS_SITTING);
      GUI_CMBT_OPEN(victim);
      send_to_char(victim, "You instinctively shift from dangerous positioning to sitting...\r\n");
      GUI_CMBT_CLOSE(victim);
    }
  }
}

void update_pos(struct char_data *victim)
{
  legendary_loadout_invalidate(victim);
  if (monster_regeneration_position(victim) || monster_ferocity_position(victim)) return;
  if (HAS_FEAT(victim, FEAT_DEATHLESS_FRENZY) && affected_by_spell(victim, SKILL_RAGE))
  {
    if (GET_HIT(victim) <= -121)
      change_position(victim, POS_DEAD);
    else
      return;
  }

  if ((GET_HIT(victim) > 0) && (GET_POS(victim) > POS_STUNNED))
    return;

  if (GET_HIT(victim) <= -11 || (IS_NPC(victim) && GET_HIT(victim) <= 0))
    change_position(victim, POS_DEAD);
  else if (GET_HIT(victim) <= -6)
    change_position(victim, POS_MORTALLYW);
  else if (GET_HIT(victim) <= -3)
    change_position(victim, POS_INCAP);
  else if (GET_HIT(victim) == 0)
    change_position(victim, POS_STUNNED);

  // hp > 0 , pos <= stunned
  else
  {
    change_position(victim, POS_RESTING);
    send_to_char(victim, "You find yourself in a resting position...\r\n");
  }
}

/* if appropriate, this function will set the 'killer' flag
   a 'killer' is someone who pkilled against the current ruleset
 */
void check_killer(struct char_data *ch, struct char_data *vict)
{
  if (PLR_FLAGGED(vict, PLR_KILLER) || PLR_FLAGGED(vict, PLR_THIEF))
    return;
  if (PLR_FLAGGED(ch, PLR_KILLER) || IS_NPC(ch) || IS_NPC(vict) || ch == vict)
    return;
  if (ROOM_FLAGGED(IN_ROOM(vict), ROOM_PEACEFUL))
  {
    send_to_char(ch, "You will not be flagged as a killer for "
                     "attempting to attack in a peaceful room...\r\n");
    return;
  }
  if (GET_LEVEL(ch) > LVL_IMMORT)
  {
    send_to_char(ch, "Normally you would've been flagged a "
                     "PKILLER for this action...\r\n");
    return;
  }
  if (GET_LEVEL(vict) > LVL_IMMORT && !IS_NPC(vict))
  {
    send_to_char(ch, "You will not be flagged as a killer for "
                     "attacking an Immortal...\r\n");
    return;
  }

  /* // We don't use the killer flag anymore -- gicker june 18, 2021
  SET_BIT_AR(PLR_FLAGS(ch), PLR_KILLER);
  send_to_char(ch, "If you want to be a PLAYER KILLER, so be it...\r\n");
  mudlog(BRF, LVL_IMMORT, TRUE, "PC Killer bit set on %s for "
                                "initiating attack on %s at %s.",
         GET_NAME(ch), GET_NAME(vict), world[IN_ROOM(vict)].name);
  */
}

/* a function that sets ch fighting victim */
/* TRUE - succeeding in engaging in combat
   FALSE - failed to engage in combat */
bool set_fighting(struct char_data *ch, struct char_data *vict)
{
  struct char_data *current = NULL, *previous = NULL;
  int delay;

  if (ch == vict || AFF_FLAGGED(ch,AFF_PETRIFIED))
    return FALSE;
  if (affected_by_spell(ch,AFFECT_MONSTER_FREEZE)) affect_from_char(ch,AFFECT_MONSTER_FREEZE);

  if (FIGHTING(ch))
  {
    core_dump();
    return FALSE;
    ;
  }

  if (char_has_mud_event(ch, eCOMBAT_ROUND))
  {
    return FALSE;
    ;
  }

  if (GET_WALKTO_LOC(ch) != 0)
  {
    send_to_char(ch, "You stop walking to '%s'",
                 get_walkto_landmark_name(walkto_vnum_to_list_row(GET_WALKTO_LOC(ch))));
    GET_WALKTO_LOC(ch) = 0;
  }

  if (GET_WALKTO_LOC(vict) != 0)
  {
    send_to_char(vict, "You stop walking to '%s'",
                 get_walkto_landmark_name(walkto_vnum_to_list_row(GET_WALKTO_LOC(vict))));
    GET_WALKTO_LOC(vict) = 0;
  }

  if (ORACLE_HAS_CURSE(ch, ORACLE_POWERLESS_PROPHECY))
    ch->player_specials->oracle_prophecy_until = time(NULL) + 6;
  if (ORACLE_HAS_CURSE(ch, ORACLE_RESTLESS) && CLASS_LEVEL(ch, CLASS_ORACLE) >= 10)
    send_to_char(ch, "Your restless visions warn you that danger is near.\r\n");

  GET_INITIATIVE(ch) = roll_initiative(ch);

  if (combat_list == NULL)
  {
    ch->next_fighting = combat_list;
    combat_list = ch;
  }
  else
  {
    for (current = combat_list; current != NULL; current = current->next_fighting)
    {
      if ((GET_INITIATIVE(ch) > GET_INITIATIVE(current)) ||
          ((GET_INITIATIVE(ch) == GET_INITIATIVE(current)) &&
           (GET_DEX_BONUS(ch) < GET_DEX_BONUS(current))))
      {
        previous = current;
        continue;
      }
      break;
    }
    if (previous == NULL)
    {
      /* First. */
      ch->next_fighting = combat_list;
      combat_list = ch;
    }
    else
    {
      ch->next_fighting = current;
      previous->next_fighting = ch;
    }
  }

  if (AFF_FLAGGED(ch, AFF_SLEEP))
    affect_from_char(ch, SPELL_SLEEP);

  /*  The char is flat footed until they take an action,
   *  but only if they are not currently fighting.  */
  if (!FIGHTING(ch))
  {
    if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_ONE_THOUGHT) && is_grouped_in_room(ch))
      ; // cannot be flat footed
    else if (!IS_NPC(ch) && (HAS_FEAT(ch, FEAT_UNCANNY_DODGE) || has_uncanny_dodge(ch)))
      ; // cannot be flat footed
    else
      SET_BIT_AR(AFF_FLAGS(ch), AFF_FLAT_FOOTED);
  }

  legendary_loadout_combat_start(ch);
  ch->clan_psionic_remainder = 0; /* Combat never banks fractional recovery. */
  FIGHTING(ch) = vict;
  start_combat_distance(ch, vict);
  if (!IS_NPC(ch))
    send_to_char(ch, "You engage %s at %d feet.\r\n", PERS(vict, ch), combat_distance(ch, vict));

  if (!CONFIG_PK_ALLOWED)
    check_killer(ch, vict);

  if (GET_INITIATIVE(ch) >= GET_INITIATIVE(vict))
    delay = 2 RL_SEC;
  else
    delay = 4 RL_SEC;

  /* make sure firing if appropriate */
  if (can_fire_ammo(ch, TRUE))
    FIRING(ch) = TRUE;

  if (has_aura_of_terror(vict) && ch->char_specials.terror_cooldown == 0)
  {
    if (!is_immune_fear(vict, ch, false) && !is_immune_mind_affecting(vict, ch, false))
    {
      ch->char_specials.terror_cooldown = 200;
      if (!savingthrow_full(vict, ch, SAVING_WILL, 0, CAST_INNATE, GET_LEVEL(vict), ENCHANTMENT,
                            AFFECT_AURA_OF_TERROR))
      {
        struct affected_type af = {0};
        new_affect(&af);
        af.spell = AFFECT_AURA_OF_TERROR;
        af.duration = 3;
        SET_BIT_AR(af.bitvector, AFF_SHAKEN);
        affect_join(ch, &af, TRUE, FALSE, FALSE, FALSE);
        act("\tW[\tDAURA OF TERROR\tW]\tn You feel tremendous fear from $n!", FALSE, vict, 0, ch,
            TO_VICT);
        act("\tW[\tDAURA OF TERROR\tW]\tn $N feels tremendous fear from YOU!", FALSE, vict, 0, ch,
            TO_CHAR);
        act("\tW[\tDAURA OF TERROR\tW]\tn $N feels tremendous fear from $n!", FALSE, vict, 0, ch,
            TO_NOTVICT);
      }
    }
  }

  /* Intimidating Presence II - Berserker Primal Warrior perk */
  if (has_berserker_intimidating_presence_2(vict))
  {
    /* Check if enemy is immune to fear/mind-affecting */
    if (!is_immune_fear(vict, ch, false) && !is_immune_mind_affecting(vict, ch, false))
    {
      /* Make a discipline check vs DC 10 + berserker level + CHA modifier */
      int dc = 10 + GET_LEVEL(vict) + GET_CHA_BONUS(vict);
      int discipline_roll = skill_check(ch, ABILITY_DISCIPLINE, dc);

      if (!discipline_roll)
      {
        /* Failed discipline check - become shaken for 3 rounds */
        struct affected_type af = {0};
        new_affect(&af);
        af.spell = ABILITY_INTIMIDATE; /* Use intimidate as the spell source */
        af.duration = 3;
        SET_BIT_AR(af.bitvector, AFF_SHAKEN);
        affect_join(ch, &af, TRUE, FALSE, FALSE, FALSE);
        act("\tR[\tDINTIMIDATING PRESENCE\tR]\tn $n's fierce presence fills you with dread!", FALSE,
            vict, 0, ch, TO_VICT);
        act("\tR[\tDINTIMIDATING PRESENCE\tR]\tn Your imposing presence unnerves $N!", FALSE, vict,
            0, ch, TO_CHAR);
        act("\tR[\tDINTIMIDATING PRESENCE\tR]\tn $N appears shaken by $n's fierce presence!", FALSE,
            vict, 0, ch, TO_NOTVICT);
      }
    }
  }

  /* start the combat loop, making sure we begin with phase "1" */
  attach_mud_event(new_mud_event(eCOMBAT_ROUND, ch, "1"), delay);

  HAS_PERFORMED_DEMORALIZING_STRIKE(ch) = FALSE;

  return TRUE;
}

/* remove a char from the list of fighting chars */
void stop_fighting(struct char_data *ch)
{
  struct char_data *temp = NULL;

  if (ch == next_combat_list)
    next_combat_list = ch->next_fighting;

  REMOVE_FROM_LIST(ch, combat_list, next_fighting);
  ch->next_fighting = NULL;
  FIGHTING(ch) = NULL;
  ch->char_specials.monster_rage_pending = 0;
  if (affected_by_spell(ch, AFFECT_MONSTER_BLOOD_RAGE))
    affect_from_char(ch, AFFECT_MONSTER_BLOOD_RAGE);
  clear_combat_distances(ch, FALSE);
  FIRING(ch) = FALSE;
  THROWING(ch) = FALSE;
  ch->char_specials.throw_opening_round = FALSE;
  if (GET_POS(ch) == POS_FIGHTING) /* in case they are position fighting */
    change_position(ch, POS_STANDING);
  update_pos(ch);

  /* don't forget to remove the fight event! */
  if (char_has_mud_event(ch, eCOMBAT_ROUND))
  {
    event_cancel_specific(ch, eCOMBAT_ROUND);
  }

  /* Cancel other combat-related events to prevent memory leaks */
  if (char_has_mud_event(ch, eSMASH_DEFENSE))
  {
    event_cancel_specific(ch, eSMASH_DEFENSE);
  }
  if (char_has_mud_event(ch, eSTUNNED))
  {
    event_cancel_specific(ch, eSTUNNED);
  }
  if (char_has_mud_event(ch, eFERAL_CHARGE_USED))
  {
    event_cancel_specific(ch, eFERAL_CHARGE_USED);
  }

  /* Reset the combat data */
  GET_TOTAL_AOO(ch) = 0;
  REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_FLAT_FOOTED);

  /* Update combat-end timestamps for once-per-combat perks */
  if (!IS_NPC(ch))
  {
    update_perfect_kill_combat_end(ch);
    update_chimeric_transmutation_combat_end(ch);
    update_cascade_combat_end(ch);

    /* Blackguard: Reset Resilient Corruption stacks when leaving combat */
    reset_blackguard_resilient_corruption(ch);

    /* Dark Revelation: Clear lored target and reset used flag */
    if (ch->char_specials.dark_revelation_mob_rnum != -1)
    {
      ch->char_specials.dark_revelation_mob_rnum = -1;
      ch->char_specials.dark_revelation_used = FALSE;
    }
  }

  if (affected_by_spell(ch, SKILL_SMITE_EVIL))
  {
    affect_from_char(ch, SKILL_SMITE_EVIL);
    send_to_char(ch, "Your smite evil affect expires.\r\n");
  }
  if (affected_by_spell(ch, SKILL_SMITE_GOOD))
  {
    send_to_char(ch, "Your smite good affect expires.\r\n");
    affect_from_char(ch, SKILL_SMITE_GOOD);
  }
  ch->player_specials->has_banishment_been_attempted = false;

  HAS_PERFORMED_DEMORALIZING_STRIKE(ch) = FALSE;
}

/* threw together this function to make corpses on the whim, originally made for
     vampire npc mob proc spawns  -zusuk */
struct obj_data *make_a_corpse_4_npcs(struct char_data *ch)
{
  char buf2[MAX_NAME_LENGTH + 64] = {'\0'};
  struct obj_data *corpse = NULL;
  int x = 0, y = 0;

  /* create the corpse object, blank prototype */
  corpse = create_obj();

  /* start setting up all the variables for a corpse */
  corpse->item_number = NOTHING;

  IN_ROOM(corpse) = NOWHERE;

  snprintf(buf2, sizeof(buf2), "corpse minion");
  corpse->name = strdup(buf2);

  snprintf(buf2, sizeof(buf2), "The corpse of a minion is lying here.");
  corpse->description = strdup(buf2);

  snprintf(buf2, sizeof(buf2), "the corpse of a minion");
  corpse->short_description = strdup(buf2);

  GET_OBJ_TYPE(corpse) = ITEM_CONTAINER;

  for (x = y = 0; x < EF_ARRAY_MAX || y < TW_ARRAY_MAX; x++, y++)
  {
    if (x < EF_ARRAY_MAX)
      GET_OBJ_EXTRA_AR(corpse, x) = 0;
    if (y < TW_ARRAY_MAX)
      corpse->obj_flags.wear_flags[y] = 0;
  }

  SET_BIT_AR(GET_OBJ_WEAR(corpse), ITEM_WEAR_TAKE);

  SET_BIT_AR(GET_OBJ_EXTRA(corpse), ITEM_NODONATE);

  GET_OBJ_VAL(corpse, 0) = 0; /* You can't store stuff in a corpse */

  GET_OBJ_VAL(corpse, 3) = 1; /* corpse identifier */

  GET_OBJ_WEIGHT(corpse) = GET_WEIGHT(ch);

  GET_OBJ_RENT(corpse) = 100000;

  GET_OBJ_TIMER(corpse) = CONFIG_MAX_PC_CORPSE_TIME;
  /* ok done setting up the corpse */

  /* place corpse in room */
  obj_to_room(corpse, IN_ROOM(ch));

  return corpse;
}

/* PC:  function for creating corpses, ch just died -zusuk */
static void make_pc_corpse(struct char_data *ch)
{
  char buf2[MAX_NAME_LENGTH + 64] = {'\0'};
  struct obj_data *corpse = NULL;
  int x = 0, y = 0;

  /* create the corpse object, blank prototype */
  corpse = create_obj();

  /* start setting up all the variables for a corpse */
  corpse->item_number = NOTHING;

  IN_ROOM(corpse) = NOWHERE;

  snprintf(buf2, sizeof(buf2), "pcorpse %s pcorpse_%s", GET_NAME(ch), GET_NAME(ch));
  corpse->name = strdup(buf2);

  snprintf(buf2, sizeof(buf2), "%sThe corpse of %s%s is lying here.", CCNRM(ch, C_NRM),
           GET_NAME(ch), CCNRM(ch, C_NRM));
  corpse->description = strdup(buf2);

  snprintf(buf2, sizeof(buf2), "%sthe corpse of %s%s", CCNRM(ch, C_NRM), GET_NAME(ch),
           CCNRM(ch, C_NRM));
  corpse->short_description = strdup(buf2);

  GET_OBJ_TYPE(corpse) = ITEM_CONTAINER;

  for (x = y = 0; x < EF_ARRAY_MAX || y < TW_ARRAY_MAX; x++, y++)
  {
    if (x < EF_ARRAY_MAX)
      GET_OBJ_EXTRA_AR(corpse, x) = 0;
    if (y < TW_ARRAY_MAX)
      corpse->obj_flags.wear_flags[y] = 0;
  }

  SET_BIT_AR(GET_OBJ_WEAR(corpse), ITEM_WEAR_TAKE);

  SET_BIT_AR(GET_OBJ_EXTRA(corpse), ITEM_NODONATE);

  GET_OBJ_VAL(corpse, 0) = 0; /* You can't store stuff in a corpse */

  GET_OBJ_VAL(corpse, 3) = 1; /* corpse identifier */

  GET_OBJ_VAL(corpse, 4) = GET_IDNUM(ch); /* save the ID on the object value */

  GET_OBJ_VAL(corpse, 5) = GET_LOST_XP(ch); /* save the xp loss into the object */

  /* todo for players? : save race, etc */
  GET_OBJ_WEIGHT(corpse) = GET_WEIGHT(ch);

  GET_OBJ_RENT(corpse) = 100000;

  GET_OBJ_TIMER(corpse) = CONFIG_MAX_PC_CORPSE_TIME;
  /* ok done setting up the corpse */

  /* place corpse in room */
  obj_to_room(corpse, IN_ROOM(ch));
}

/* NPC:  function for creating corpses, ch just died */
static void make_corpse(struct char_data *ch, struct char_data *killer)
{
  char buf2[MAX_NAME_LENGTH + 64] = {'\0'};
  struct obj_data *corpse = NULL, *o = NULL;
  struct obj_data *money = NULL;
  int i = 0, x = 0, y = 0;

#if !defined(CAMPAIGN_DL)
  /* handle mobile death that should not leave a corpse */
  if (IS_NPC(ch))
  { /* necessary check because of morphed druids */
    if (IS_UNDEAD(ch) || IS_ELEMENTAL(ch) || IS_INCORPOREAL(ch))
    {
      GUI_CMBT_OPEN(ch);
      send_to_char(ch, "You feel your body crumble to dust!\r\n");
      GUI_CMBT_CLOSE(ch);

      GUI_CMBT_NOTVICT_OPEN(ch, NULL);
      act("With a final moan $n crumbles to dust!", FALSE, ch, NULL, NULL, TO_ROOM);
      GUI_CMBT_NOTVICT_CLOSE(ch, NULL);

      /* transfer gold */
      if (GET_GOLD(ch) > 0)
      {
        /* duplication loophole */
        if (IS_NPC(ch) || ch->desc)
        {
          money = create_money(GET_GOLD(ch));
          obj_to_room(money, IN_ROOM(ch));
          /* Note: corpse is NULL here - don't try to add money to it */
        }
        GET_GOLD(ch) = 0;
      }
      extract_char(ch);
      return;
    }
  } /* if we continue on, we need to actually make a corpse.... */
#endif

  /* Check if this is a golem that died - drop materials before creating corpse */
  if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_GOLEM) && ch->master)
  {
    /* Recover materials (25% of original cost) from golem death */
    extern void recover_golem_materials(struct char_data * ch, struct char_data * golem,
                                        int recovery_percent);
    if (!IS_NPC(ch->master))
      ch->master->char_specials.saved.golem_stored_hp = 0;
    recover_golem_materials(ch->master, ch, 25);
  }

  /* create the corpse object, blank prototype */
  corpse = create_obj();

  /* start setting up all the variables for a corpse */
  corpse->item_number = NOTHING;
  IN_ROOM(corpse) = NOWHERE;
  corpse->name = strdup("corpse");

  snprintf(buf2, sizeof(buf2), "%sThe corpse of %s%s is lying here.", CCNRM(ch, C_NRM),
           GET_NAME(ch), CCNRM(ch, C_NRM));
  corpse->description = strdup(buf2);

  snprintf(buf2, sizeof(buf2), "%sthe corpse of %s%s", CCNRM(ch, C_NRM), GET_NAME(ch),
           CCNRM(ch, C_NRM));
  corpse->short_description = strdup(buf2);

  GET_OBJ_TYPE(corpse) = ITEM_CONTAINER;
  for (x = y = 0; x < EF_ARRAY_MAX || y < TW_ARRAY_MAX; x++, y++)
  {
    if (x < EF_ARRAY_MAX)
      GET_OBJ_EXTRA_AR(corpse, x) = 0;
    if (y < TW_ARRAY_MAX)
      corpse->obj_flags.wear_flags[y] = 0;
  }
  SET_BIT_AR(GET_OBJ_WEAR(corpse), ITEM_WEAR_TAKE);
  SET_BIT_AR(GET_OBJ_EXTRA(corpse), ITEM_NODONATE);
  GET_OBJ_VAL(corpse, 0) = 0; /* You can't store stuff in a corpse */
  GET_OBJ_VAL(corpse, 8) = IS_NPC(ch) ? GET_NPC_RACE(ch) : 0; /* race type/family */
  GET_OBJ_VAL(corpse, 9) = GET_SIZE(ch);                      /* size */
  GET_OBJ_VAL(corpse, 3) = 1;                                 /* corpse identifier */
  GET_OBJ_VAL(corpse, 4) = IS_NPC(ch) ? 0 : GET_IDNUM(ch);    /* player ID if PC, 0 if NPC */
  GET_OBJ_VAL(corpse, 6) = IS_NPC(ch) ? GET_LEVEL(ch) : 0;    /* mob level */
  GET_OBJ_VAL(corpse, 7) =
      (IS_NPC(ch) && AFF_FLAGGED(ch, AFF_CHARM) && ch->master && !IS_NPC(ch->master))
          ? 1
          : 0; /* player charmed */
  GET_OBJ_WEIGHT(corpse) = GET_WEIGHT(ch) + IS_CARRYING_W(ch);
  GET_OBJ_RENT(corpse) = 100000;
  if (IS_NPC(ch))
    GET_OBJ_TIMER(corpse) = CONFIG_MAX_NPC_CORPSE_TIME;
  else
    GET_OBJ_TIMER(corpse) = CONFIG_MAX_PC_CORPSE_TIME;
  // was the corpse killed while being blood drained?
  // If so we want to set drainKilled, so the corpse can
  // be raised as vampire spawn.
  if (ch->char_specials.drainKilled)
    corpse->drainKilled = true;
  // The character's short desc for things like vampire spawn
  corpse->char_sdesc = strdup(ch->player.short_descr);

  /* ok done setting up the corpse */

  /* transfer character's inventory to the corpse */
  corpse->contains = ch->carrying;
  for (o = corpse->contains; o != NULL; o = o->next_content)
    o->in_obj = corpse;
  object_list_new_owner(corpse, NULL);

  /* transfer character's equipment to the corpse */
  for (i = 0; i < NUM_WEARS; i++)
    if (GET_EQ(ch, i))
    {
      struct obj_data *obj;
      remove_otrigger(GET_EQ(ch, i), ch);
      obj = unequip_char(ch, i);
      if (obj)
        obj_to_obj(obj, corpse);
    }

  /* transfer gold */
  if (GET_GOLD(ch) > 0)
  {
    /* following 'if' clause added to fix gold duplication loophole. The above
     * line apparently refers to the old "partially log in, kill the game
     * character, then finish login sequence" duping bug. The duplication has
     * been fixed (knock on wood) but the test below shall live on, for a
     * while. -gg 3/3/2002 */
    if (IS_NPC(ch) || ch->desc)
    {
      money = create_money(GET_GOLD(ch));
      obj_to_obj(money, corpse);
    }
    GET_GOLD(ch) = 0;
  }
  /* empty out inventory and carrying-number and carrying-weight */
  ch->carrying = NULL;
  IS_CARRYING_N(ch) = 0;
  IS_CARRYING_W(ch) = 0;

  /* place filled corpse in room */
  obj_to_room(corpse, IN_ROOM(ch));
  if (killer && IS_NPC(ch))
    web_notify_corpse_loot(find_treasure_recipient(killer), ch, corpse);
}

#if !defined(CAMPAIGN_FR) && !defined(CAMPAIGN_DL)
/* When ch kills victim */
static void change_alignment(struct char_data *ch, struct char_data *victim)
{
  int old_alignment;
  /* Player alignment is chosen deliberately and does not drift from kills. */
  if (!IS_NPC(ch))
    return;
  old_alignment = GET_ALIGNMENT(ch);
  if (GET_ALIGNMENT(victim) < GET_ALIGNMENT(ch) && !rand_number(0, 19))
  {
    if (GET_ALIGNMENT(ch) < 1000)
      GET_ALIGNMENT(ch)
    ++;
  }
  else if (GET_ALIGNMENT(victim) > GET_ALIGNMENT(ch) && !rand_number(0, 19))
  {
    if (GET_ALIGNMENT(ch) > -1000)
      GET_ALIGNMENT(ch)
    --;
  }

  /* new alignment change algorithm: if you kill a monster with alignment A,
   * you move 1/16th of the way to having alignment -A.  Simple and fast. */
  //  GET_ALIGNMENT(ch) += (-GET_ALIGNMENT(victim) - GET_ALIGNMENT(ch)) / 16;
  if (GET_ALIGNMENT(ch) != old_alignment)
    epic_destiny_alignment_refresh(ch);
}
#endif

/* a function for 'audio' effect of killing, notifies neighboring
 room of a nearby death */
void death_cry(struct char_data *ch)
{
  int door = -1;
  struct descriptor_data *pt = NULL;

  if (IS_NPC(ch))
  {
    switch (GET_MOB_VNUM(ch))
    {
      /* special custom death cry messages can be placed here for NPCs! */

    case THE_PRISONER:
      /* no message here, special one in zone_procs.c code */
      break;

    case DRACOLICH_PRISONER:

      for (pt = descriptor_list; pt; pt = pt->next)
      {
        if (pt->character)
        {
          send_to_char(pt->character,
                       "\tLWith a final horrifying wail, the skeletal remains of the Prisoner\n\r"
                       "fall to the ground with a resounding thud.\tn"
                       "\n\r\n\r\n\r\twThe mighty \tLPrisoner \twfinally ceases to move.\tn\r\n");
        }
      }

      break;

    case CELESTIAL_LEVIATHAN:

      for (pt = descriptor_list; pt; pt = pt->next)
      {
        if (pt->character)
        {
          send_to_char(pt->character,
                       "\tLWith a final musical trumpet, the \tWCelestial \tYLeviathan\tn\n\r"
                       "crashes to the ground with a thunderous thud.\tn"
                       "\n\r\n\r\n\r\twThe colossal \tWCelestial \tYLeviathan \twfinally ceases to "
                       "breathe.\tn\r\n");
        }
      }

      break;

    default:

      /* this is the default NPC message */
      GUI_CMBT_NOTVICT_OPEN(ch, NULL);
      act("Your blood freezes as you hear $n's death cry.", FALSE, ch, 0, 0, TO_ROOM);
      GUI_CMBT_NOTVICT_CLOSE(ch, NULL);

      for (door = 0; door < DIR_COUNT; door++)
      {
        if (CAN_GO(ch, door))
        {
          send_to_room(world[IN_ROOM(ch)].dir_option[door]->to_room,
                       "Your blood freezes as you hear someone's death cry.\r\n");
        }
      }
      break;
    }
  }
  else /* this is the default PC message */
  {
    GUI_CMBT_NOTVICT_OPEN(ch, NULL);
    act("Your blood freezes as you hear $n's death cry.", FALSE, ch, 0, 0, TO_ROOM);
    GUI_CMBT_NOTVICT_CLOSE(ch, NULL);

    for (door = 0; door < DIR_COUNT; door++)
    {
      if (CAN_GO(ch, door))
      {
        send_to_room(world[IN_ROOM(ch)].dir_option[door]->to_room,
                     "Your blood freezes as you hear someone's death cry.\r\n");
      }
    }
  }
}

/* this message is a replacement in our new (temporary?) death system */
void death_message(struct char_data *ch)
{
  GUI_CMBT_OPEN(ch);
  send_to_char(ch, "\r\n");
  send_to_char(ch, "\tD'||''|.   '||''''|      |     |''||''| '||'  '||' \tn\r\n");
  send_to_char(ch, "\tD ||   ||   ||  .       |||       ||     ||    ||  \tn\r\n");
  send_to_char(ch, "\tD ||    ||  ||''|      |  ||      ||     ||''''||  \tn\r\n");
  send_to_char(ch, "\tD ||    ||  ||        .''''|.     ||     ||    ||  \tn\r\n");
  send_to_char(ch, "\tD.||...|'  .||.....| .|.  .||.   .||.   .||.  .||. \tn\r\n");
  send_to_char(ch, "\r\n");
  send_to_char(ch, "\tYTIPS - \tRbe creative and tenacious!\tn\r\n");
  send_to_char(ch, "1) Try stocking up on disposables such as scrolls, potions and wands\r\n");
  send_to_char(ch, "2) Try bringing some friends with you, if you can't find someone on chat - "
                   "check our discord\r\n");
  send_to_char(ch, "3) Try a 'respec' and selecting different feats\r\n");
  send_to_char(ch, "4) Upgrade your gear, check out the bazaar, player shops and quest shop in "
                   "sanctus for some nice upgrades\r\n");
  send_to_char(ch, "5) Try gaining some levels\r\n");
  send_to_char(ch, "6) Try hiring a mercenary\r\n");
  send_to_char(ch, "7) Try different tactics for the battle, such as hit-and-run\r\n");
  send_to_char(ch, "\r\n");
  send_to_char(ch, "\r\n");
  send_to_char(ch, "You awaken... you realize someone has resurrected you...\r\n");
  send_to_char(ch, "\r\n");
  GUI_CMBT_CLOSE(ch);
}

/* Added quest completion for all group members if they are in the room.
 * Oct 6, 2014 - Ornir. */
void kill_quest_completion_check(struct char_data *killer, struct char_data *ch)
{
  struct group_data *group = NULL;
  struct char_data *k = NULL;
  struct iterator_data it;

  /* dummy checks */
  if (!killer)
    return;
  if (!ch)
    return;

  /* Match XP attribution: a nearby pet owner's party earns kill credit. */
  if (IS_PET(killer) && !IS_NPC(killer->master) && IN_ROOM(killer->master) == IN_ROOM(killer))
    killer = killer->master;

  /* check for killer first */
  autoquest_trigger_check(killer, ch, NULL, 0, AQ_MOB_KILL);
  autoquest_trigger_check(killer, ch, NULL, 0, AQ_MOB_MULTI_KILL);

  /* check for all group members next */
  group = GROUP(killer);

  if (group != NULL)
  {
    /* Initialize the iterator */

    for (k = (struct char_data *)merge_iterator(&it, group->members); k != NULL;
         k = (struct char_data *)next_in_list(&it))
    {
      if (k == killer) /* should not need this */
        continue;
      if (IS_PET(k))
        continue;
      if (IN_ROOM(k) == IN_ROOM(killer))
      {
        autoquest_trigger_check(k, ch, NULL, 0, AQ_MOB_KILL);
        autoquest_trigger_check(k, ch, NULL, 0, AQ_MOB_MULTI_KILL);
      }
    }
    /* Be kind, rewind. */
    remove_iterator(&it);
  }
}

/* IMPORTANT: Player characters (PCs) are NEVER extracted from the game when they die!
 * - NPCs are extracted (removed from game completely) when they die
 * - PCs remain in the game world after death - they are moved to a respawn room
 * - PCs keep their connection and can continue playing after death
 * - This is why we handle affects differently for PCs vs NPCs below
 *
 * PC death: we are not extracting OR creating corpses.  Open to
 * restoring corpse creation upon creation of a good corpse
 * saving solution so we do not have to worry about copyover
 * or crashes deleting all of the PC's gear */
time_t monster_resurrection_cooldown(int vnum)
{
  char path[128]; FILE *fp; long long until;
  if (vnum<0) return 0;
  snprintf(path,sizeof(path),"etc/monster_resurrection_%d",vnum);
  fp=fopen(path,"r");
  if (!fp) return errno==ENOENT ? 0 : time(NULL)+SECS_PER_MUD_YEAR;
  if (flock(fileno(fp),LOCK_SH)!=0) { fclose(fp); return time(NULL)+SECS_PER_MUD_YEAR; }
  if (fscanf(fp,"%lld",&until)!=1) { fclose(fp); return time(NULL)+SECS_PER_MUD_YEAR; }
  fclose(fp); return (time_t)until;
}

/* Unique prototype cooldown is durable across resets and server restarts.
 * Fail closed if the record cannot be read or committed. */
static bool monster_resurrection_reserve(struct char_data *ch)
{
  char path[128]; FILE *fp; long long until=0, now=(long long)time(NULL);
  int fd; bool created=FALSE;
  room_rnum room;
  if (!ch || !IS_NPC(ch) || ch->master || !IS_MOB(ch) ||
      ch->monster_resurrection_room<=0 ||
      (room=real_room(ch->monster_resurrection_room))==NOWHERE ||
      ROOM_FLAGGED(room,ROOM_DEATH)) return FALSE;
  snprintf(path,sizeof(path),"etc/monster_resurrection_%d",GET_MOB_VNUM(ch));
  fd=open(path,O_RDWR|O_CREAT|O_EXCL,0600);
  if (fd>=0) created=TRUE;
  else if (errno==EEXIST) fd=open(path,O_RDWR);
  if (fd<0) { log("SYSERR: Cannot open monster resurrection cooldown %s",path); return FALSE; }
  if (flock(fd,LOCK_EX)!=0) { close(fd); return FALSE; }
  fp=fdopen(fd,"r+");
  if (!fp) { close(fd); return FALSE; }
  if (!created && fscanf(fp,"%lld",&until)!=1) { fclose(fp); return FALSE; }
  if (until>now) { fclose(fp); return FALSE; }
  rewind(fp);
  if (fprintf(fp,"%lld\n",now+(long long)SECS_PER_MUD_YEAR)<0 || fflush(fp)!=0 ||
      ftruncate(fileno(fp),ftell(fp))!=0 || fsync(fileno(fp))!=0)
  { log("SYSERR: Cannot save monster resurrection cooldown %s",path); fclose(fp); return FALSE; }
  if (fclose(fp)!=0) return FALSE;
  return TRUE;
}

void raw_kill(struct char_data *ch, struct char_data *killer)
{
  struct char_data *k, *temp;
  struct affected_type af = {0}; /* Zero-initialize to prevent stack garbage */
  struct char_data *pet_owner = is_persistent_pet(ch) ? ch->master : NULL;
  bool revivable_pet = is_revivable_pet(ch);
  bool resurrect = monster_resurrection_reserve(ch);

  /* Class companions are recreated with call. Save their owner-side progress
   * before death detaches the pet; only purchased pets enter fallen storage. */
  if (pet_owner && !IS_NPC(pet_owner))
  {
    remember_eidolon_training(ch);
    remember_called_training(ch);
    if (!revivable_pet)
      send_to_char(pet_owner, "%s has fallen. Use 'call' to summon your class companion again.\r\n",
                   PERS(ch, pet_owner));
  }
  if (revivable_pet && pet_owner && !IS_NPC(pet_owner))
  {
    if (!archive_fallen_pet(ch))
    {
      GET_HIT(ch) = MAX(1, GET_HIT(ch));
      GET_POS(ch) = POS_STANDING;
      if (FIGHTING(ch))
        stop_fighting(ch);
      send_to_char(
          pet_owner,
          "Your pet could not be stored safely; it has been kept alive with its gear.\r\n");
      return;
    }
  }

  remember_sivak_kill(killer, ch);

  if (!IS_NPC(ch))
  {
    if (ch->trade)
      cancel_trade(ch, "Trade canceled because someone died.\r\n");
    clear_trade_invites(ch, "Trade request canceled because someone died.\r\n");
  }

  /* stop relevant fighting */
  if (FIGHTING(ch))
    stop_fighting(ch);

  for (k = combat_list; k; k = temp)
  {
    temp = k->next_fighting;
    if (FIGHTING(k) == ch)
      stop_fighting(k);
  }

  /* Clear all events immediately after stopping fighting to prevent race conditions
   * This must happen before any state changes to avoid combat events executing
   * on a character being processed for death */
  clear_char_event_list(ch);

  /* clear all affections */
  if (IS_NPC(ch))
  {
    /* NPCs will be extracted, so avoid recalculating stats */
    while (ch->affected)
      affect_remove_no_total(ch, ch->affected);
  }
  else
  {
    /* For players, use affect_remove_no_total to avoid MSDP updates during death
     * The heap can be corrupted during death processing, and MSDP protocol updates
     * can trigger memory allocations that crash. Players will have their stats
     * properly recalculated after respawn. */
    while (ch->affected)
      affect_remove_no_total(ch, ch->affected);
  }

  REMOVE_BIT_AR(AFF_FLAGS(ch),AFF_PETRIFIED);
  ch->char_specials.petrify_suicide_pending=FALSE;

  /* Wipe character from the memory of hunters and other intelligent NPCs... */
  for (temp = character_list; temp; temp = temp->next)
  {
    /* PCs can't use MEMORY, and don't use HUNTING() */
    if (!IS_NPC(temp))
      continue;
    /* If "temp" is hunting our extracted char, stop the hunt. */
    if (HUNTING(temp) == ch)
      HUNTING(temp) = NULL;
    /* If "temp" has allocated memory data and our ch is a PC, forget the
     * extracted character (if he/she is remembered) */
    if (!IS_NPC(ch) && MEMORY(temp))
      forget(temp, ch); /* forget() is safe to use without a check. */
  }

  /* handle pets */
  if (ch->followers || ch->master) // handle followers
    die_follower(ch);
  save_char_pets(ch);
  if (pet_owner && !IS_NPC(pet_owner))
    save_char_pets(pet_owner);

  /* group handling */
  if (GROUP(ch))
  {
    send_identity_to_group(ch, GROUP(ch), ch, "$n has died.\r\n");

    /* we used to kick players out of groups here, but we changed that.. now only NPCs */
    if (IS_NPC(ch))
      leave_group(ch);
  }

  if (revivable_pet && pet_owner && !IS_NPC(pet_owner))
  {
    send_to_char(pet_owner,
                 "%s has fallen. Use 'pets fallen' to revive it or recover its gear.\r\n",
                 PERS(ch, pet_owner));
    {
      int slot;
      for (slot = 0; slot < NUM_WEARS; slot++)
        if (GET_EQ(ch, slot))
          extract_obj(unequip_char(ch, slot));
      while (ch->carrying)
        extract_obj(ch->carrying);
    }
    extract_char(ch); /* Its equipment and inventory are safely stored; no corpse or loot. */
    return;
  }

  /* ordinary commands work in scripts -welcor */
  GET_POS(ch) = POS_STANDING;
  if (killer && !(IS_NPC(ch) && ch->monster_split_spawn))
  {
    if (death_mtrigger(ch, killer))
    {
      if (!killer->char_specials.post_combat_messages)
        death_cry(ch);
    }
  }
  else
    death_cry(ch);

  GET_POS(ch) = POS_DEAD;
  /* end making ordinary commands work in scripts */

  /* make sure group gets credit for kill if ch involved in autoquest auto-quest */
  if (!IS_NPC(ch) || !ch->monster_split_spawn) kill_quest_completion_check(killer, ch);

  /* Clear the action queue */
  clear_action_queue(GET_QUEUE(ch));

  /* random treasure drop, other related drops */
  if (killer && ch && IS_NPC(ch) && !ch->monster_split_spawn)
  {
    determine_treasure(find_treasure_recipient(killer), ch);
    if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_HUNTS_TARGET))
    {
      if (remove_hunts_mob(ch))
        drop_hunt_mob_rewards(killer, ch);
    }
  }

  /* spec-abil saves on exit, so make sure this does not save */
  DOOM(ch) = 0;
  TENACIOUS_PLAGUE(ch) = 0;
  INCENDIARY(ch) = 0;
  CLOUDKILL(ch) = 0;
  GET_MARK(killer) = NULL;
  GET_MARK_ROUNDS(killer) = 0;
  if (GET_STUDIED_TARGET(killer))
  {
    GET_STUDIED_TARGET(killer) = NULL;
  }

  if (resurrect)
  {
    struct obj_data *obj; int slot;
    room_rnum destination=real_room(ch->monster_resurrection_room);
    act("$n's body dissolves into corruption, leaving $s possessions behind!",FALSE,ch,NULL,NULL,TO_ROOM);
    for (slot=0;slot<NUM_WEARS;slot++)
      if (GET_EQ(ch,slot)) obj_to_room(unequip_char(ch,slot),IN_ROOM(ch));
    while ((obj=ch->carrying)!=NULL) { obj_from_char(obj); obj_to_room(obj,IN_ROOM(ch)); }
    if (GET_GOLD(ch)>0) { obj_to_room(create_money(GET_GOLD(ch)),IN_ROOM(ch)); GET_GOLD(ch)=0; }
    ch->char_specials.monster_resurrection_avoid_until=time(NULL)+SECS_PER_MUD_YEAR;
    char_from_room(ch); char_to_room(ch,destination);
    affect_total(ch); GET_HIT(ch)=GET_MAX_HIT(ch);
    GET_MOVE(ch)=GET_MAX_MOVE(ch); GET_POS(ch)=POS_STANDING;
    act("$n reforms from a cloud of corruption!",FALSE,ch,NULL,NULL,TO_ROOM);
    return;
  }

  /* final handling, primary difference between npc/pc death */
  if (IS_NPC(ch))
  {
    /* added a switch here for special handling of special mobiles -zusuk */
    switch (GET_MOB_VNUM(ch))
    {
    case THE_PRISONER:
      /* this is the head/dracolich transitions */
      prisoner_on_death(ch);
      /* extraction!  *SLURRRRRRRRRRRRRP* */
      extract_char(ch);
      break;

    case DRACOLICH_PRISONER:

      /* we are ending the event here! */
      if (IS_STAFF_EVENT && STAFF_EVENT_NUM == THE_PRISONER_EVENT)
        end_staff_event(STAFF_EVENT_NUM);
      /* this is our indication to the staff event code that the prisoner has already been killed and shouldn't be started */
      prisoner_heads = -2;
      /*****/

      make_corpse(ch, killer);
      /* extraction!  *SLURRRRRRRRRRRRRP* */
      extract_char(ch);

      break;

    default:
      make_corpse(ch, killer);
      /* extraction!  *SLURRRRRRRRRRRRRP* */
      extract_char(ch);
      break;
    }
  }
  else if (IN_ARENA(ch) || IN_ARENA(killer))
  {
    /* no corpse - arena */

    /* move the character out of the room */
    char_from_room(ch);

    /* death message */
    death_message(ch);

    /* get you back to life */
    GET_HIT(ch) = GET_MAX_HIT(ch);
    update_pos(ch);

    /* move char to starting room of arena */
    char_to_room(ch, real_room(CONFIG_ARENA_DEATH));
    act("$n appears in the middle of the room.", TRUE, ch, 0, 0, TO_ROOM);
    look_at_room(ch, 0);
    entry_memory_mtrigger(ch);
    greet_mtrigger(ch, -1);
    greet_memory_mtrigger(ch);

    /* Recalculate stats after respawn since we used affect_remove_no_total during death */
    affect_total(ch);

    /* make sure not casting! */
    resetCastingData(ch);

    /* save! */
    save_char(ch, 0);
    Crash_delete_crashfile(ch);
  }
  else
  { /* real DEATH! */
    /* create the corpse */
    if (!IN_ARENA(ch) && !IN_ARENA(killer))
      make_pc_corpse(ch);

    /* move the character out of the room */
    char_from_room(ch);

    /* death message */
    death_message(ch);

    /* get you back to life */
    GET_HIT(ch) = 1;
    update_pos(ch);

    // Apply recently deceased affect
    new_affect(&af);
    af.spell = AFFECT_RECENTLY_DIED;
    af.location = APPLY_NONE;
    af.modifier = 0;
    af.duration = 30; // 3 minutes
    affect_join(ch, &af, FALSE, FALSE, FALSE, FALSE);

    /* move char to starting room */
    char_to_room(ch, r_mortal_start_room);
    act("$n appears in the middle of the room.", TRUE, ch, 0, 0, TO_ROOM);
    look_at_room(ch, 0);
    entry_memory_mtrigger(ch);
    greet_mtrigger(ch, -1);
    greet_memory_mtrigger(ch);

    /* Recalculate stats after respawn since we used affect_remove_no_total during death */
    affect_total(ch);

    /* make sure not casting! */
    resetCastingData(ch);

    /* save! */
    save_char(ch, 0);
    Crash_delete_crashfile(ch);

    /* "punishment" for death */
    start_action_cooldown(ch, atSTANDARD, 12 RL_SEC);
  }

  /* autoquest system check point -Zusuk */
  if (killer)
  {
    autoquest_trigger_check(killer, NULL, NULL, 0, AQ_MOB_SAVE);
    autoquest_trigger_check(killer, NULL, NULL, 0, AQ_ROOM_CLEAR);
  }
}

/* called after striking the mortal blow to ch */
#define XP_LOSS_FACTOR 5 /*20%*/

void die(struct char_data *ch, struct char_data *killer)
{
  legendary_effects_cancel(ch);
  epic_destiny_effects_cancel(ch);
  ch->legendary_knockdown = false;
  if (!IS_NPC(ch)) oracle_bones_release_owned(ch);
  if (!killer)
    return;
  struct char_data *temp, *temp_next;
  struct descriptor_data *pt;
  int xp_to_lvl = level_exp(ch, GET_LEVEL(ch) + 1) - level_exp(ch, GET_LEVEL(ch));
  int penalty = xp_to_lvl / XP_LOSS_FACTOR;

  penalty = penalty * CONFIG_DEATH_EXP_LOSS / 100;

  if (GET_LEVEL(ch) <= 6)
  {
    /* no xp loss for newbs - Bakarus */
  }
  else if (IS_STAFF_EVENT && STAFF_EVENT_NUM == THE_PRISONER_EVENT)
  {
    /* no exp loss during the prisoner event */
  }
  else
  {
    // if not a newbie then bang that xp! - Bakarus
    if (!IN_ARENA(ch) && !IN_ARENA(killer))
    {
      /* we are storing lost xp for ressurect */
      GET_LOST_XP(ch) = gain_exp(ch, -penalty, GAIN_EXP_MODE_DEATH);
    }
  }

  if (!IS_NPC(ch))
  {
    REMOVE_BIT_AR(PLR_FLAGS(ch), PLR_KILLER);
    REMOVE_BIT_AR(PLR_FLAGS(ch), PLR_THIEF);
    REMOVE_BIT_AR(PLR_FLAGS(ch), PLR_SALVATION);
    if (AFF_FLAGGED(ch, AFF_SPELLBATTLE))
      REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_SPELLBATTLE);
    SPELLBATTLE(ch) = 0;
    wildshape_return(ch);
    GET_LAST_ROOM(ch) = 0;
  }

  /* clear grapple */
  if (GRAPPLE_TARGET(ch))
  {
    if (ch->char_specials.grapple_attached)
      clear_grapple(GRAPPLE_TARGET(ch), ch);
    else
      GRAPPLE_TARGET(ch) = NULL;
  }
  for (temp = character_list; temp; temp = temp_next)
  {
    temp_next = temp->next;
    if (GRAPPLE_TARGET(temp) == ch)
    {
      clear_grapple(temp, ch);
    }
  }

  /* clear guard */
  if (GUARDING(ch))
  {
    GUARDING(ch) = NULL;
  }
  temp_next = NULL;
  for (temp = character_list; temp; temp = temp_next)
  {
    temp_next = temp->next;
    if (GUARDING(temp) == ch)
    {
      GUARDING(temp) = NULL;
    }
  }

  /* Info-Kill mobs against player, print info about the death of this player by the mob to the world
   * TODO: add info channel for these guys */
  if (IS_NPC(killer) && MOB_FLAGGED(killer, MOB_INFO_KILL_PLR))
  {
    for (pt = descriptor_list; pt; pt = pt->next)
    {
      if (IS_PLAYING(pt) && pt->character)
      {
        if (GROUP(ch) && GROUP(ch)->members->iSize)
        {
          send_to_char(pt->character,
                       "\tR[\tW%s\tR]\tn %s of %s's group has been defeated by %s!\r\n",
                       MOB_FLAGGED(killer, MOB_HUNTS_TARGET) ? "Hunt" : "Info", GET_NAME(ch),
                       GET_NAME(ch->group->leader), GET_NAME(killer));
        }
        else if (IS_NPC(ch) && ch->master)
        {
          send_to_char(pt->character, "\tR[\tW%s\tR]\tn %s's follower has been defeated by %s!\r\n",
                       MOB_FLAGGED(killer, MOB_HUNTS_TARGET) ? "Hunt" : "Info",
                       GET_NAME(ch->master), GET_NAME(killer));
        }
        else
        {
          send_to_char(pt->character, "\tR[\tW%s\tR]\tn %s has been defeated by %s!\r\n",
                       MOB_FLAGGED(killer, MOB_HUNTS_TARGET) ? "Hunt" : "Info", GET_NAME(ch),
                       GET_NAME(killer));
        }
      }
    }
  }

  /* Info-Kill mobs, print info about the death of this mob to the world
   * TODO: add info channel for these guys */
  if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_INFO_KILL))
  {
    for (pt = descriptor_list; pt; pt = pt->next)
    {
      if (IS_PLAYING(pt) && pt->character)
      {
        if (GROUP(killer) && GROUP(killer)->members->iSize)
        {
          send_to_char(pt->character, "\tR[\tW%s\tR]\tn %s of %s's group has defeated %s!\r\n",
                       MOB_FLAGGED(ch, MOB_HUNTS_TARGET) ? "Hunt" : "Info", GET_NAME(killer),
                       GET_NAME(killer->group->leader), GET_NAME(ch));
        }
        else if (IS_NPC(killer) && killer->master)
        {
          send_to_char(pt->character, "\tR[\tW%s\tR]\tn %s's follower has defeated %s!\r\n",
                       MOB_FLAGGED(ch, MOB_HUNTS_TARGET) ? "Hunt" : "Info",
                       GET_NAME(killer->master), GET_NAME(ch));
        }
        else
        {
          send_to_char(pt->character, "\tR[\tW%s\tR]\tn %s has defeated %s!\r\n",
                       MOB_FLAGGED(ch, MOB_HUNTS_TARGET) ? "Hunt" : "Info", GET_NAME(killer),
                       GET_NAME(ch));
        }
      }
    }
  }

  perform_draconian_death_throes(ch);

  /* Zealous Smite: Restore a smite use when killing with smite evil */
  if (killer && !IS_NPC(killer) && has_paladin_zealous_smite(killer) &&
      affected_by_spell(killer, SKILL_SMITE_EVIL) && IS_EVIL(ch))
  {
    struct mud_event_data *pMudEvent = char_has_mud_event(killer, eSMITE_EVIL);

    if (pMudEvent && pMudEvent->sVariables)
    {
      int uses = 0;
      if (sscanf(pMudEvent->sVariables, "uses:%d", &uses) == 1 && uses > 0)
      {
        /* Reduce uses by 1 to restore a smite use */
        uses--;
        if (pMudEvent->sVariables)
          free(pMudEvent->sVariables);

        char buf[128];
        snprintf(buf, sizeof(buf), "uses:%d", uses);
        pMudEvent->sVariables = strdup(buf);

        send_to_char(killer, "\tWYour righteous fury is restored by slaying %s!\tn\r\n",
                     GET_NAME(ch));
      }
    }
  }

  /* Blackguard: Doom Cleave - free attack on kill */
  if (killer && !IS_NPC(killer) && has_perk(killer, PERK_BLACKGUARD_DOOM_CLEAVE) &&
      IN_ROOM(killer) != NOWHERE)
  {
    send_to_char(killer, "\tRYour profane fury grants you an extra cleave attack!\tn\r\n");
    /* Will handle free attack in next combat round via handle_cleave() */
    /* The flag/state for this is set implicitly by the cleave logic */
  }

  raw_kill(ch, killer);
}

/* Award each eligible group member their full XP reward. */
static void perform_group_gain(struct char_data *ch, int base, struct char_data *victim)
{
  struct legendary_xp_context source;
  legendary_xp_kill_context(&source, victim);
  int share, hap_share;

  share = MIN(CONFIG_MAX_EXP_GAIN, MAX(1, base));
  award_purchased_pet_exp(ch, victim, share);
  award_companion_training_exp(ch, victim, share);

  if ((IS_HAPPYHOUR) && (IS_HAPPYEXP))
  {
    /* This only reports the correct amount - the calc is done in gain_exp */
    hap_share = share + (int)((float)share * ((float)HAPPY_EXP / (float)(100)));
    share = MIN(CONFIG_MAX_EXP_GAIN, MAX(1, hap_share));
  }

  if (!ch->char_specials.post_combat_messages)
  {
    if (share > 1)
      send_to_char(ch, "You receive %d experience points.\r\n",
                   gain_exp_with_source(ch, share, GAIN_EXP_MODE_GROUP, &source));
    else
    {
      send_to_char(ch, "You receive one measly little experience point!\r\n");
      gain_exp_with_source(ch, share, GAIN_EXP_MODE_GROUP, &source);
    }
  }
  else
  {
    gain_exp_with_source(ch, share, GAIN_EXP_MODE_GROUP, &source);
  }

#if !defined(CAMPAIGN_FR) && !defined(CAMPAIGN_DL)
  change_alignment(ch, victim);
#endif
}

/* Calculate the full reward for each eligible group member. */
#if defined(CAMPAIGN_DL)
#define BONUS_PER_MEMBER 10
#else
#define BONUS_PER_MEMBER 2
#endif

static void group_gain(struct char_data *ch, struct char_data *victim)
{
  int tot_members = 0, base = 0, tot_gain = 0;
  struct char_data *k;
  int party_level = 0;

  /* count total members in group and total party level */
  /* Beginner's Note: Reset simple_list iterator before use to prevent
   * cross-contamination from previous iterations. Without this reset,
   * if simple_list was used elsewhere and not completed, it would
   * continue from where it left off instead of starting fresh. */
  simple_list(NULL);

  while ((k = (struct char_data *)simple_list(GROUP(ch)->members)) != NULL)
  {
    if (IS_PET(k))
    {
      continue;
    }

    if (IN_ROOM(ch) == IN_ROOM(k))
    {
      tot_members++;
      party_level += GET_LEVEL(k);
    }
  }

  /* what is our average party level? */
  if (tot_members)
    party_level /= tot_members;

  /* Each member receives the kill reward without a party-size penalty. */
  tot_gain = GET_EXP(victim) / 3;

  /* Calculate level-difference bonus */
  if (GET_LEVEL(victim) > party_level)
  {
    if (IS_NPC(ch))
      tot_gain += MAX(0, (tot_gain * MIN(4, (GET_LEVEL(victim) - party_level))) / 8);
    else
      tot_gain += MAX(0, (tot_gain * MIN(8, (GET_LEVEL(victim) - party_level))) / 8);
  }

  /* prevent illegal xp creation when killing players */
  if (!IS_NPC(victim))
    tot_gain = MIN(CONFIG_MAX_EXP_LOSS * 2 / 3, tot_gain);

  base = tot_members >= 1 ? tot_gain : 0;

  /* if mob isn't within X levels, don't give xp -zusuk */
#if !defined(CAMPAIGN_DL)
  if ((GET_LEVEL(victim) + CONFIG_EXP_LEVEL_DIFFERENCE) < party_level)
    base = 1;
#endif

  /* XP bonus for groupping */
  if (tot_members > 1)
    base = 1 + base * ((100 + (tot_members * BONUS_PER_MEMBER)) / 100);

#if defined(CAMPAIGN_DL)
  if (GET_LEVEL(victim) < 18)
    if ((GET_LEVEL(victim) + CONFIG_EXP_LEVEL_DIFFERENCE) < party_level)
      base /= 2;
#endif

  /* Beginner's Note: Reset simple_list iterator before use to prevent
   * cross-contamination from previous iterations. Without this reset,
   * if simple_list was used elsewhere and not completed, it would
   * continue from where it left off instead of starting fresh. */
  simple_list(NULL);

  while ((k = (struct char_data *)simple_list(GROUP(ch)->members)) != NULL)
  {
    if (IS_PET(k))
      continue;
    if (IN_ROOM(k) == IN_ROOM(ch))
      perform_group_gain(k, base, victim);
  }
}
#undef BONUS_PER_MEMBER

/* called for splitting xp if NOT in a group (engine) */
static void solo_gain(struct char_data *ch, struct char_data *victim)
{
  struct legendary_xp_context source;
  legendary_xp_kill_context(&source, victim);
  int exp = 0, happy_exp = 0;

  /* the base exp is the totally victim's exp divided by 3, limited by config */
  exp = MIN(CONFIG_MAX_EXP_GAIN, GET_EXP(victim) / 3);

  /* Calculate level-difference bonus */
  if (GET_LEVEL(victim) > GET_LEVEL(ch))
  {
    if (IS_NPC(ch))
      exp += MAX(0, (exp * MIN(4, (GET_LEVEL(victim) - GET_LEVEL(ch)))) / 8);
    else
      exp += MAX(0, (exp * MIN(8, (GET_LEVEL(victim) - GET_LEVEL(ch)))) / 8);
  }

  /* minimum of 1 xp point */
  exp = MAX(exp, 1);

#if defined(CAMPAIGN_DL)
  if (GET_LEVEL(victim) < 18)
    if ((GET_LEVEL(victim) + CONFIG_EXP_LEVEL_DIFFERENCE) < GET_LEVEL(ch))
      exp /= 2;
#else
  /* if mob isn't within X levels, don't give xp -zusuk */
  if ((GET_LEVEL(victim) + CONFIG_EXP_LEVEL_DIFFERENCE) < GET_LEVEL(ch))
    exp = 1;
#endif

  /* avoid xp abuse in PvP */
  if (!IS_NPC(victim))
    exp = MIN(CONFIG_MAX_EXP_LOSS * 2 / 3, exp);

  award_purchased_pet_exp(ch, victim, exp);
  award_companion_training_exp(ch, victim, exp);

  /* happyhour bonus XP */
  if (IS_HAPPYHOUR && IS_HAPPYEXP)
  {
    happy_exp = exp + (int)((float)exp * ((float)HAPPY_EXP / (float)(100)));
    exp = MAX(happy_exp, 1);
  }

  if (exp > 1)
    send_to_char(ch, "You receive %d experience points.\r\n",
                 gain_exp_with_source(ch, exp, GAIN_EXP_MODE_SOLO, &source));
  else
  {
    send_to_char(ch, "You receive one lousy experience point.\r\n");
    gain_exp_with_source(ch, exp, GAIN_EXP_MODE_SOLO, &source);
  }

#if !defined(CAMPAIGN_FR) && !defined(CAMPAIGN_DL)
  change_alignment(ch, victim);
#endif
}

/* this function replaces the #w or #W with an appropriate weapon
   constant dependent on plural or not */
static char *replace_string(const char *str, const char *weapon_singular, const char *weapon_plural)
{
  static char buf[MEDIUM_STRING] = {'\0'};
  char *cp = buf;

  for (; *str; str++)
  {
    if (*str == '#')
    {
      switch (*(++str))
      {
      case 'W':
        for (; *weapon_plural; *(cp++) = *(weapon_plural++))
          ;
        break;
      case 'w':
        for (; *weapon_singular; *(cp++) = *(weapon_singular++))
          ;
        break;
      default:
        *(cp++) = '#';
        break;
      }
    }
    else
      *(cp++) = *str;

    *cp = 0;
  } /* For */

  return (buf);
}

/* message for doing damage with a weapon */
static void dam_message(int dam, struct char_data *ch, struct char_data *victim, int w_type,
                        int offhand)
{
  int msgnum = -1, hp = 0, pct = 0;

  hp = GET_HIT(victim);
  if (GET_HIT(victim) < 1)
    hp = 1;

  pct = 100 * dam / hp;

  if (dam && pct <= 0)
    pct = 1;

  if (affected_by_spell(ch, SKILL_DRHRT_CLAWS) && w_type != TYPE_BITE)
    w_type = TYPE_CLAW;

  static struct dam_weapon_type
  {
    const char *to_room;
    const char *to_char;
    const char *to_victim;
  } dam_weapons[] = {
      /* use #w for singular (i.e. "slash") and #W for plural (i.e. "slashes") */
      {"\tn$n tries to #w \tn$N, but misses.\tn", /* 0: 0     */
       "You try to #w \tn$N, but miss.\tn", "\tn$n tries to #w you, but misses.\tn"},
      {"\tn$n \tYbarely grazes \tn$N \tYas $e #W $M.\tn", /* 1: dam <= 2% */
       "\tMYou barely graze \tn$N \tMas you #w $M.\tn",
       "\tn$n \tRbarely grazes you as $e #W you.\tn"},
      {"\tn$n \tYnicks \tn$N \tYas $e #W $M.\tn", /* 2: dam <= 4% */
       "\tMYou nick \tn$N \tMas you #w $M.\tn", "\tn$n \tRnicks you as $e #W you.\tn"},
      {"\tn$n \tYbarely #W \tn$N\tY.\tn", /* 3: dam <= 6%  */
       "\tMYou barely #w \tn$N\tM.\tn", "\tn$n \tRbarely #W you.\tn"},
      {"\tn$n \tY#W \tn$N\tY.\tn", /* 4: dam <= 8%  */
       "\tMYou #w \tn$N\tM.\tn", "\tn$n \tR#W you.\tn"},
      {"\tn$n \tY#W \tn$N \tYhard.\tn", /* 5: dam <= 11% */
       "\tMYou #w \tn$N \tMhard.\tn", "\tn$n \tR#W you hard.\tn"},
      {"\tn$n \tY#W \tn$N \tYvery hard.\tn", /* 6: dam <= 14%  */
       "\tMYou #w \tn$N \tMvery hard.\tn", "\tn$n \tR#W you very hard.\tn"},
      {"\tn$n \tY#W \tn$N \tYextremely hard.\tn", /* 7: dam <= 18%  */
       "\tMYou #w \tn$N \tMextremely hard.\tn", "\tn$n \tR#W you extremely hard.\tn"},
      {"\tn$n \tYinjures \tn$N \tYwith $s #w.\tn", /* 8: dam <= 22%  */
       "\tMYou injure \tn$N \tMwith your #w.\tn", "\tn$n \tRinjures you with $s #w.\tn"},
      {"\tn$n \tYwounds \tn$N \tYwith $s #w.\tn", /* 9: dam <= 27% */
       "\tMYou wound \tn$N \tMwith your #w.\tn", "\tn$n \tRwounds you with $s #w.\tn"},
      {"\tn$n \tYinjures \tn$N \tYharshly with $s #w.\tn", /* 10: dam <= 32%  */
       "\tMYou injure \tn$N \tMharshly with your #w.\tn",
       "\tn$n \tRinjures you harshly with $s #w.\tn"},
      {"\tn$n \tYseverely wounds \tn$N \tYwith $s #w.\tn", /* 11: dam <= 40% */
       "\tMYou severely wound \tn$N \tMwith your #w.\tn",
       "\tn$n \tRseverely wounds you with $s #w.\tn"},
      {"\tn$n \tYinflicts grave damage on \tn$N\tY with $s #w.\tn", /* 12: dam <= 50% */
       "\tMYou inflict grave damage on \tn$N \tMwith your #w.\tn",
       "\tn$n \tRinflicts grave damage on you with $s #w.\tn"},
      {"\tn$n \tYnearly kills \tn$N\tY with $s deadly #w!!\tn", /* (13): > 51   */
       "\tMYou nearly kill \tn$N \tMwith your deadly #w!!\tn",
       "\tn$n \tRnearly kills you with $s deadly #w!!\tn"}};

  static struct dam_ranged_weapon_type
  {
    const char *to_room;
    const char *to_char;
    const char *to_victim;
  } dam_ranged[] = {
      {"*WHOOSH* $n fires $p at $N but misses!", /* 0: 0     */
       "\ty*WHOOSH*\ty you fire \tn$p\ty at \tn$N \tybut \tYmiss!\tn",
       "*WHOOSH* $n fires $p at you but misses!"},
      {"*THWISH* $n fires $p at $N grazing $M.", /* 1: dam <= 2% */
       "\t[f500]*THWISH*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]grazing $M.\tn",
       "]*THWISH* $n fires $p at you grazing you."},
      {"*THWISH* $n fires $p at $N nicking $M.", /* 2: dam <= 4% */
       "\t[f500]*THWISH*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]nicking $M.\tn",
       "*THWISH* $n fires $p at you nicking you."},
      {"*THWISH* $n fires $p at $N *THUNK* barely damaging $M.", /* 3: dam <= 6%  */
       "\t[f500]*THWISH*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THUNK* barely "
       "damaging $M.\tn",
       "*THWISH* $n fires $p at you *THUNK* barely damaging you."},
      {"*THWISH* $n fires $p at $N *THUNK* damaging $M.", /* 4: dam <= 8%  */
       "\t[f500]*THWISH*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THUNK* damaging "
       "$M.",
       "*THWISH* $n fires $p at you *THUNK* damaging you."},
      {"*THWISH* $n fires $p at $N *THUNK* damaging $M moderately!", /* 5: dam <= 11% */
       "\t[f500]*THWISH*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THUNK* damaging "
       "$M moderately!\tn",
       "*THWISH* $n fires $p at you *THUNK* damaging you moderately!"},
      {"*THWISH* $n fires $p at $N *THUNK* damaging $M badly!", /* 6: dam <= 14%  */
       "\t[f500]*THWISH*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THUNK* damaging "
       "$M badly!\tn",
       "*THWISH* $n fires $p at you *THUNK* damaging you badly!"},
      {"*THWISH* $n fires $p at $N *THUNK* injuring $M harshly!", /* 7: dam <= 18%  */
       "\t[f500]*THWISH*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THUNK* injuring "
       "$M harshly!\tn",
       "*THWISH* $n fires $p at you *THUNK* injuring you harshly!"},
      {"*THWISH* $n fires $p at $N *THWAK* severely injuring $M!", /* 8: dam <= 22%  */
       "\t[f500]*THWISH*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THWAK* severely "
       "injuring $M!\tn",
       "*THWISH* $n fires $p at you *THWAK* severely injuring you!"},
      {"*THWISH* $n fires $p at $N *THWAK* causing serious wounds to $M!", /* 9: dam <= 27% */
       "\t[f500]*THWISH*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THWAK* causing "
       "serious wounds to $M!\tn",
       "*THWISH* $n fires $p at you *THWAK* causing serious wounds to you!"},
      {"*THFFFT* $n fires $p at $N *THWAK* damaging $M gravely!", /* 10: dam <= 32%  */
       "\t[f500]*THFFFT*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THWAK* damaging "
       "$M gravely!\tn",
       "*THFFFT* $n fires $p at you *THWAK* damaging you gravely!"},
      {"*THFFFT* $n fires $p at $N *THWAK* severely wounding $M!", /* 11: dam <= 40% */
       "\t[f500]*THFFFT*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THWAK* severely "
       "wounding $M!\tn",
       "*THFFFT* $n fires $p at you *THWAK* severely wounding you!"},
      {"*THFFFT* $n fires $p at $N *THWAK* lethally wounding $M!", /* 12: dam <= 50% */
       "\t[f500]*THFFFT*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THWAK* lethally "
       "wounding $M!\tn",
       "*THFFFT* $n fires $p at you *THWAK* lethally wounding you!"},
      {"*THFFFT* $n fires $p at $N *THWAK* nearly killing $M!", /* (13): > 51   */
       "\t[f500]*THFFFT*\tn \t[f030]you fire \tn$p\tn \t[f030]at \tn$N\tn \t[f030]*THWAK* nearly "
       "killing $M!\tn",
       "*THFFFT* $n fires $p at you *THWAK* nearly killing you!"}};

  w_type -= TYPE_HIT; /* Change to base of table with text */

  if (pct == 0)
    msgnum = 0;
  else if (pct <= 2)
    msgnum = 1;
  else if (pct <= 4)
    msgnum = 2;
  else if (pct <= 6)
    msgnum = 3;
  else if (pct <= 8)
    msgnum = 4;
  else if (pct <= 11)
    msgnum = 5;
  else if (pct <= 14)
    msgnum = 6;
  else if (pct <= 18)
    msgnum = 7;
  else if (pct <= 22)
    msgnum = 8;
  else if (pct <= 27)
    msgnum = 9;
  else if (pct <= 32)
    msgnum = 10;
  else if (pct <= 40)
    msgnum = 11;
  else if (pct <= 50)
    msgnum = 12;
  else
    msgnum = 13;

  /* ranged, not dead */
  if (offhand == 2 && last_missile && GET_POS(victim) > POS_DEAD)
  {
    /* damage message to room */
    /* as a temporary solution we are sending a funky signal (ACT_CONDENSE_VALUE) via the hide_invisible field
         for condensed combat mode handling -zusuk */
    act(dam_ranged[msgnum].to_room, ACT_CONDENSE_VALUE, ch, last_missile, victim, TO_NOTVICT);

    /* damage message to damager */
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
    {
      CNDNSD(ch)->num_times_attacking++;
      CNDNSD(ch)->num_times_hit_targets_ranged++;
    }
    else
    {
      act(dam_ranged[msgnum].to_char, FALSE, ch, last_missile, victim, TO_CHAR);
      send_to_char(ch, CCNRM(ch, C_CMP));
    }

    /* damage message to damagee */
    if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED) && CNDNSD(victim))
    {
      CNDNSD(victim)->num_times_others_attack_you++;
      CNDNSD(victim)->num_times_hit_by_others_ranged++;
    }
    else
    {
      send_to_char(victim, CCRED(victim, C_CMP));
      act(dam_ranged[msgnum].to_victim, FALSE, ch, last_missile, victim, TO_VICT | TO_SLEEP);
      send_to_char(victim, CCNRM(victim, C_CMP));
    }
  }

  /* non ranged, not dead */
  else if (GET_POS(victim) > POS_DEAD)
  {
    char *buf = NULL;

    /* damage message to observers (to room) */
    buf = replace_string(dam_weapons[msgnum].to_room, attack_hit_text[w_type].singular,
                         attack_hit_text[w_type].plural);
    GUI_CMBT_NOTVICT_OPEN(ch, victim);
    /* as a temporary solution we are sending a funky signal (ACT_CONDENSE_VALUE) via the hide_invisible field
         for condensed combat mode handling -zusuk */
    act(buf, ACT_CONDENSE_VALUE, ch, NULL, victim, TO_NOTVICT);
    GUI_CMBT_NOTVICT_CLOSE(ch, victim);

    /* damage message to damager (to_ch) */
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
    {
      CNDNSD(ch)->num_times_attacking++;
      CNDNSD(ch)->num_times_hit_targets_melee++;
    }
    else
    {
      buf = replace_string(dam_weapons[msgnum].to_char, attack_hit_text[w_type].singular,
                           attack_hit_text[w_type].plural);
      GUI_CMBT_OPEN(ch);
      act(buf, FALSE, ch, NULL, victim, TO_CHAR);
      send_to_char(ch, CCNRM(ch, C_CMP));
      GUI_CMBT_CLOSE(ch);
    }

    /* damage message to damagee (to_vict) */
    if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED) && CNDNSD(victim))
    {
      CNDNSD(victim)->num_times_others_attack_you++;
      CNDNSD(victim)->num_times_hit_by_others_melee++;
    }
    else
    {
      buf = replace_string(dam_weapons[msgnum].to_victim, attack_hit_text[w_type].singular,
                           attack_hit_text[w_type].plural);
      GUI_CMBT_OPEN(victim);
      act(buf, FALSE, ch, NULL, victim, TO_VICT | TO_SLEEP);
      send_to_char(victim, CCNRM(victim, C_CMP));
      GUI_CMBT_CLOSE(victim);
    }
  }
  else
  {
  }
}

/*  message for doing damage with a spell or skill. Also used for weapon
 *  damage on miss and death blows. */
/* took out attacking-staff-messages -zusuk*/
/* this is so trelux's natural attack reflects an actual object */
#define TRELUX_CLAWS 800

int skill_message(int dam, struct char_data *ch, struct char_data *vict, int attacktype,
                  int dualing)
{
  int i, j, nr, return_value = SKILL_MESSAGE_MISS_FAIL;
  struct message_type *msg;
  struct obj_data *opponent_weapon = GET_EQ(vict, WEAR_WIELD_1);
  struct obj_data *weap = GET_EQ(ch, WEAR_WIELD_1);
  struct obj_data *shield = NULL;
  int (*name)(struct char_data *ch, void *me, int cmd, const char *argument);
  bool is_ranged = FALSE;
  bool show_ability_damage = (attacktype == SKILL_SLAM || attacktype == SKILL_BITE);
  char ability_damage_message[MAX_STRING_LENGTH];

  if (DEBUGMODE)
  {
    send_to_char(
        ch,
        "Debug - We are in skill_message(), dam %d, ch %s, vict %s, attacktype %d, dualing %d\r\n",
        dam, GET_NAME(ch), PERS(vict, ch), attacktype, dualing);
    send_to_char(
        vict,
        "Debug - We are in skill_message(), dam %d, ch %s, vict %s, attacktype %d, dualing %d\r\n",
        dam, PERS(ch, vict), GET_NAME(vict), attacktype, dualing);
  }

  /* attacker weapon */
  if (GET_EQ(ch, WEAR_WIELD_2H))
    weap = GET_EQ(ch, WEAR_WIELD_2H);
  else if (dualing == 1)
    weap = GET_EQ(ch, WEAR_WIELD_OFFHAND);

  /* special handling for Trelux */
  if (GET_RACE(ch) == RACE_TRELUX)
  {
    weap = read_object(TRELUX_CLAWS, VIRTUAL);
    attacktype = TYPE_CLAW;
  }

  if (affected_by_spell(ch, SKILL_DRHRT_CLAWS))
    attacktype = TYPE_CLAW;

  /* ranged weapon - general check and we want the missile to serve as our weapon */
  if ((dualing == ATTACK_TYPE_RANGED) && ranged_ammunition(ch))
  {
    is_ranged = TRUE;
    weap = ranged_ammunition(ch);
  }

  /* defender weapon for parry message */
  if (!opponent_weapon)
  {
    opponent_weapon = GET_EQ(vict, WEAR_WIELD_2H);
  }

  if (!opponent_weapon)
  { /* maybe no weapon in main hand, but offhand has one */
    opponent_weapon = GET_EQ(vict, WEAR_WIELD_OFFHAND);
  }

  if (GET_EQ(vict, WEAR_WIELD_1) && GET_EQ(vict, WEAR_WIELD_OFFHAND))
  {
    if (rand_number(0, 1))
      opponent_weapon = GET_EQ(vict, WEAR_WIELD_1);
    else
      opponent_weapon = GET_EQ(vict, WEAR_WIELD_OFFHAND);
  }

  /* These attacks use a shield as a weapon. */
  if ((attacktype == SKILL_SHIELD_PUNCH) || (attacktype == SKILL_SHIELD_CHARGE) ||
      (attacktype == SKILL_SHIELD_SLAM))
    weap = GET_EQ(ch, WEAR_SHIELD);

  for (i = 0; i < MAX_MESSAGES; i++)
  {
    /* first search through our messages trying to match the attacktype */
    if (fight_messages[i].a_type == attacktype)
    {
      /* might have several messages for that attacktype, pick a random one */
      nr = dice(1, fight_messages[i].number_of_attacks);
      /* increment the messages until we get to that selected message */
      for (j = 1, msg = fight_messages[i].msg; (j < nr) && msg; j++)
        msg = msg->next;
      /* we now have a message! */

      /* old location of staff-messages */

      /* we did some damage or deathblow */
      if (dam != 0)
      {
        if (GET_POS(vict) == POS_DEAD)
        {
          /* death messages */

          /* Don't send redundant color codes for TYPE_SUFFERING & other types
           * of damage without attacker_msg. */

          if (is_ranged)
          {
            /* ranged attack death blow */
            /* death message to room */
            act("* THWISH * $n fires $p at $N * THUNK * $E \tRcollapses\tn to the ground!", FALSE,
                ch, weap, vict, TO_NOTVICT);
            /* death message to damager */
            act("* THWISH * you fire $p at $N * THUNK * $E \tRcollapses\tn to the ground!", FALSE,
                ch, weap, vict, TO_CHAR);
            /* death message to damagee */
            act("* THWISH * $n fires $p at you * THUNK * you \tRcollapse\tn to the ground!", FALSE,
                ch, weap, vict, TO_VICT | TO_SLEEP);

            return SKILL_MESSAGE_DEATH_BLOW; /* no reason to stay here */
          }
          else
          {
            /* NOT ranged death blow */
            if (msg->die_msg.attacker_msg)
            {
              send_to_char(ch, CCYEL(ch, C_CMP));
              if (show_ability_damage)
              {
                snprintf(ability_damage_message, sizeof(ability_damage_message), "%s (%d damage)",
                         msg->die_msg.attacker_msg, dam);
                act(ability_damage_message, FALSE, ch, weap, vict, TO_CHAR);
              }
              else
                act(msg->die_msg.attacker_msg, FALSE, ch, weap, vict, TO_CHAR);
              send_to_char(ch, CCNRM(ch, C_CMP));
            }

            send_to_char(vict, CCRED(vict, C_CMP));
            act(msg->die_msg.victim_msg, FALSE, ch, weap, vict, TO_VICT | TO_SLEEP);
            send_to_char(vict, CCNRM(vict, C_CMP));

            act(msg->die_msg.room_msg, FALSE, ch, weap, vict, TO_NOTVICT);

            return SKILL_MESSAGE_DEATH_BLOW;
          }
        }
        else
        {
          /* we did some damage, but not dead */

          if (msg->hit_msg.attacker_msg && ch != vict)
          {
            if (!show_ability_damage && !IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
            {
              CNDNSD(ch)->num_times_attacking++;
              CNDNSD(ch)->num_times_hit_targets++;
            }
            else
            {
              send_to_char(ch, CCYEL(ch, C_CMP));
              if (show_ability_damage)
              {
                snprintf(ability_damage_message, sizeof(ability_damage_message), "%s (%d damage)",
                         msg->hit_msg.attacker_msg, dam);
                act(ability_damage_message, FALSE, ch, weap, vict, TO_CHAR);
              }
              else
                act(msg->hit_msg.attacker_msg, FALSE, ch, weap, vict, TO_CHAR);
              send_to_char(ch, CCNRM(ch, C_CMP));
            }
          }

          if (!IS_NPC(vict) && PRF_FLAGGED(vict, PRF_CONDENSED) && CNDNSD(vict))
          {
            CNDNSD(vict)->num_times_others_attack_you++;
            CNDNSD(vict)->num_times_hit_by_others++;
          }
          else
          {
            send_to_char(vict, CCRED(vict, C_CMP));
            act(msg->hit_msg.victim_msg, FALSE, ch, weap, vict, TO_VICT | TO_SLEEP);
            send_to_char(vict, CCNRM(vict, C_CMP));
          }

          /* as a temporary solution we are sending a funky signal (ACT_CONDENSE_VALUE) via the hide_invisible field
               for condensed combat mode handling -zusuk */
          act(msg->hit_msg.room_msg, ACT_CONDENSE_VALUE, ch, weap, vict, TO_NOTVICT);

          return SKILL_MESSAGE_GENERIC_HIT;
        } /* end 'did some damage but not dead' section */

      } /* end if-check for situation where we did some damage */
      else if (ch != vict)
      {
        /* dam == 0, we did not do any damage! */

        if (DEBUGMODE)
        {
          send_to_char(ch,
                       "Debug - We are in skill_message() - ZERO DAMAGE, dam %d, ch %s, vict %s, "
                       "attacktype %d, dualing %d\r\n",
                       dam, GET_NAME(ch), PERS(vict, ch), attacktype, dualing);
          send_to_char(vict,
                       "Debug - We are in skill_message() - ZERO DAMAGE, dam %d, ch %s, vict %s, "
                       "attacktype %d, dualing %d\r\n",
                       dam, PERS(ch, vict), GET_NAME(vict), attacktype, dualing);
        }

        /* do we have armor that can stop a blow? */
        struct obj_data *armor = GET_EQ(vict, WEAR_BODY);
        int armor_val = -1;
        if (armor)
          armor_val = GET_OBJ_VAL(armor, 1); /* armor type */

        /* insert more colorful defensive messages here */

        /* shield block */
        if ((shield = GET_EQ(vict, WEAR_SHIELD)) && !rand_number(0, 3))
        {
          return_value = SKILL_MESSAGE_MISS_SHIELDBLOCK;

          if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
          {
            CNDNSD(ch)->num_times_attacking++;
          }
          else
          {
            send_to_char(ch, CCYEL(ch, C_CMP));
            act("$N blocks your attack with $p!", FALSE, ch, shield, vict, TO_CHAR);
            send_to_char(ch, CCNRM(ch, C_CMP));
          }

          if (!IS_NPC(vict) && PRF_FLAGGED(vict, PRF_CONDENSED) && CNDNSD(vict))
          {
            CNDNSD(vict)->num_times_others_attack_you++;
            CNDNSD(vict)->num_times_shieldblock++;
          }
          else
          {
            send_to_char(vict, CCRED(vict, C_CMP));
            act("You block $n's attack with $p!", FALSE, ch, shield, vict, TO_VICT | TO_SLEEP);
            send_to_char(vict, CCNRM(vict, C_CMP));
          }

          /* as a temporary solution we are sending a funky signal (ACT_CONDENSE_VALUE) via the hide_invisible field
               for condensed combat mode handling -zusuk */
          act("$N blocks $n's attack with $p!", ACT_CONDENSE_VALUE, ch, shield, vict, TO_NOTVICT);

          /* fire any shieldblock specs we might have */
          name = obj_index[GET_OBJ_RNUM(shield)].func;
          if (name)
            (name)(vict, shield, 0, "shieldblock");

          /* parry */
        }
        else if (opponent_weapon && !rand_number(0, 2))
        {
          return_value = SKILL_MESSAGE_MISS_PARRY;

          if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
          {
            CNDNSD(ch)->num_times_attacking++;
          }
          else
          {
            send_to_char(ch, CCYEL(ch, C_CMP));
            act("$N parries your attack with $p!", FALSE, ch, opponent_weapon, vict, TO_CHAR);
            send_to_char(ch, CCNRM(ch, C_CMP));
          }

          if (!IS_NPC(vict) && PRF_FLAGGED(vict, PRF_CONDENSED) && CNDNSD(vict))
          {
            CNDNSD(vict)->num_times_others_attack_you++;
            CNDNSD(vict)->num_times_parry++;
          }
          else
          {
            send_to_char(vict, CCRED(vict, C_CMP));
            act("You parry $n's attack with $p!", FALSE, ch, opponent_weapon, vict,
                TO_VICT | TO_SLEEP);
            send_to_char(vict, CCNRM(vict, C_CMP));
          }

          /* as a temporary solution we are sending a funky signal (ACT_CONDENSE_VALUE) via the hide_invisible field
               for condensed combat mode handling -zusuk */
          act("$N parries $n's attack with $p!", ACT_CONDENSE_VALUE, ch, opponent_weapon, vict,
              TO_NOTVICT);

          /* fire any parry specs we might have */
          name = obj_index[GET_OBJ_RNUM(opponent_weapon)].func;
          if (name)
            (name)(vict, opponent_weapon, 0, "parry");

          /* glance off armor */
        }
        else if (armor && armor_list[armor_val].armorType > ARMOR_TYPE_NONE && !rand_number(0, 2))
        {
          return_value = SKILL_MESSAGE_MISS_GLANCE;

          if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
          {
            CNDNSD(ch)->num_times_attacking++;
          }
          else
          {
            send_to_char(ch, CCYEL(ch, C_CMP));
            act("Your attack glances off $p, protecting $N!", FALSE, ch, armor, vict, TO_CHAR);
            send_to_char(ch, CCNRM(ch, C_CMP));
          }

          if (!IS_NPC(vict) && PRF_FLAGGED(vict, PRF_CONDENSED) && CNDNSD(vict))
          {
            CNDNSD(vict)->num_times_others_attack_you++;
            CNDNSD(vict)->num_times_glance++;
          }
          else
          {
            send_to_char(vict, CCRED(vict, C_CMP));
            act("$n's attack glances off $p!", FALSE, ch, armor, vict, TO_VICT | TO_SLEEP);
            send_to_char(vict, CCNRM(vict, C_CMP));
          }

          /* as a temporary solution we are sending a funky signal (ACT_CONDENSE_VALUE) via the hide_invisible field
               for condensed combat mode handling -zusuk */
          act("$n's attack glances off $p, protecting $N!", ACT_CONDENSE_VALUE, ch, armor, vict,
              TO_NOTVICT);

          /* fire any glance specs we might have */
          name = obj_index[GET_OBJ_RNUM(armor)].func;
          if (name)
            (name)(vict, armor, 0, "glance");
        }
        else
        {
          /* we fell through to generic miss message from file */

          return_value = SKILL_MESSAGE_MISS_GENERIC;

          /* default to miss messages in-file */
          if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
          {
            CNDNSD(ch)->num_times_attacking++;
          }
          else
          {
            if (msg->miss_msg.attacker_msg)
            {
              send_to_char(ch, CCYEL(ch, C_CMP));
              act(msg->miss_msg.attacker_msg, FALSE, ch, weap, vict, TO_CHAR);
              send_to_char(ch, CCNRM(ch, C_CMP));
            }
          }

          if (!IS_NPC(vict) && PRF_FLAGGED(vict, PRF_CONDENSED) && CNDNSD(vict))
          {
            CNDNSD(vict)->num_times_others_attack_you++;
            CNDNSD(vict)->num_times_dodge++;
          }
          else
          {
            send_to_char(vict, CCRED(vict, C_CMP));
            act(msg->miss_msg.victim_msg, FALSE, ch, weap, vict, TO_VICT | TO_SLEEP);
            send_to_char(vict, CCNRM(vict, C_CMP));
          }

          /* as a temporary solution we are sending a funky signal (ACT_CONDENSE_VALUE) via the hide_invisible field
               for condensed combat mode handling -zusuk */
          act(msg->miss_msg.room_msg, ACT_CONDENSE_VALUE, ch, weap, vict, TO_NOTVICT);

          /* fire any dodge specs we might have, right now its only on weapons */
          if (opponent_weapon)
          {
            name = obj_index[GET_OBJ_RNUM(opponent_weapon)].func;
            if (name)
            {
              (name)(vict, opponent_weapon, 0, "dodge");
            }
          }
        }
      } /* this ends our check for a scenario where no damage is inflicted */

      return (return_value);
    } /* attacktype check */
  } /* for loop for damage messages */

  return (return_value); /* did not find a message to use? */
}
#undef TRELUX_CLAWS

// this is just like damage reduction, except applies to certain type

int compute_energy_absorb(struct char_data *ch, int dam_type)
{
  int dam_reduction = 0;

  /* universal bonuses */
  if (HAS_FEAT(ch, FEAT_ENERGY_RESISTANCE))
    dam_reduction += HAS_FEAT(ch, FEAT_ENERGY_RESISTANCE);

  switch (dam_type)
  {
  case DAM_FIRE:
    if (affected_by_spell(ch, SPELL_RESIST_ENERGY))
      dam_reduction += 3;
    if (affected_by_spell(ch, SPELL_PROTECTION_FROM_ENERGY))
      dam_reduction += get_char_affect_modifier(ch, SPELL_PROTECTION_FROM_ENERGY, APPLY_SPECIAL);
    if (HAS_FEAT(ch, FEAT_TIEFLING_HELLISH_RESISTANCE))
      dam_reduction += 10;
    if (HAS_EVOLUTION(ch, EVOLUTION_FIENDISH_APPEARANCE))
      dam_reduction += get_evolution_appearance_save_bonus(ch);
    /* Elemental Attunement I */
    if (!IS_NPC(ch))
      dam_reduction += get_monk_elemental_attunement_i_rank(ch);
    /* Elemental Resistance I & II */
    if (!IS_NPC(ch))
    {
      dam_reduction += get_monk_elemental_resistance_i_rank(ch) * 5;
      if (has_monk_elemental_resistance_ii(ch))
        dam_reduction += 5;
    }
    /* Elemental Attunement III adds +20 resistance per rank */
    if (!IS_NPC(ch))
      dam_reduction += get_monk_elemental_attunement_iii_rank(ch) * 20;
    /* Berserker Elemental Resistance */
    if (!IS_NPC(ch))
      dam_reduction += get_berserker_elemental_resistance(ch);
    /* Elemental Embodiment (Fire) - immunity to fire */
    if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
        GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 1)
      dam_reduction += 999; /* Effective immunity */
    break;
  case DAM_COLD:
    /* Encased in Ice provides immunity to cold damage */
    if (AFF_FLAGGED(ch, AFF_ENCASED_IN_ICE))
      dam_reduction += 999; /* Effective immunity */
    if (affected_by_spell(ch, SPELL_RESIST_ENERGY))
      dam_reduction += 3;
    if (affected_by_spell(ch, SPELL_PROTECTION_FROM_ENERGY))
      dam_reduction += get_char_affect_modifier(ch, SPELL_PROTECTION_FROM_ENERGY, APPLY_SPECIAL);
    if (HAS_FEAT(ch, FEAT_VAMPIRE_ENERGY_RESISTANCE) && CAN_USE_VAMPIRE_ABILITY(ch))
      dam_reduction += 10;
    if (HAS_FEAT(ch, FEAT_CELESTIAL_RESISTANCE))
      dam_reduction += 5;
    /* Elemental Attunement I */
    if (!IS_NPC(ch))
      dam_reduction += get_monk_elemental_attunement_i_rank(ch);
    /* Elemental Resistance I & II */
    if (!IS_NPC(ch))
    {
      dam_reduction += get_monk_elemental_resistance_i_rank(ch) * 5;
      if (has_monk_elemental_resistance_ii(ch))
        dam_reduction += 5;
    }
    /* Elemental Attunement III adds +20 resistance per rank */
    if (!IS_NPC(ch))
      dam_reduction += get_monk_elemental_attunement_iii_rank(ch) * 20;
    /* Berserker Elemental Resistance */
    if (!IS_NPC(ch))
      dam_reduction += get_berserker_elemental_resistance(ch);
    /* Elemental Embodiment (Water) - immunity to cold and water */
    if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
        GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 2)
      dam_reduction += 999; /* Effective immunity */
    break;
  case DAM_AIR:
    if (affected_by_spell(ch, SPELL_RESIST_ENERGY))
      dam_reduction += 3;
    if (affected_by_spell(ch, SPELL_PROTECTION_FROM_ENERGY))
      dam_reduction += get_char_affect_modifier(ch, SPELL_PROTECTION_FROM_ENERGY, APPLY_SPECIAL);
    /* Elemental Embodiment (Air) - immunity to air and electric */
    if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
        GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 3)
      dam_reduction += 999; /* Effective immunity */
    break;
  case DAM_EARTH:
    if (affected_by_spell(ch, SPELL_RESIST_ENERGY))
      dam_reduction += 3;
    if (affected_by_spell(ch, SPELL_PROTECTION_FROM_ENERGY))
      dam_reduction += get_char_affect_modifier(ch, SPELL_PROTECTION_FROM_ENERGY, APPLY_SPECIAL);
    /* Elemental Embodiment (Earth) - immunity to earth */
    if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
        GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 4)
      dam_reduction += 999; /* Effective immunity */
    break;
  case DAM_ACID:
    if (affected_by_spell(ch, SPELL_RESIST_ENERGY))
      dam_reduction += 3;
    if (affected_by_spell(ch, SPELL_PROTECTION_FROM_ENERGY))
      dam_reduction += get_char_affect_modifier(ch, SPELL_PROTECTION_FROM_ENERGY, APPLY_SPECIAL);
    if (HAS_FEAT(ch, FEAT_CELESTIAL_RESISTANCE))
      dam_reduction += 5;
    if (HAS_EVOLUTION(ch, EVOLUTION_FIENDISH_APPEARANCE))
      dam_reduction += get_evolution_appearance_save_bonus(ch);
    /* Elemental Attunement I */
    if (!IS_NPC(ch))
      dam_reduction += get_monk_elemental_attunement_i_rank(ch);
    /* Elemental Resistance I & II */
    if (!IS_NPC(ch))
    {
      dam_reduction += get_monk_elemental_resistance_i_rank(ch) * 5;
      if (has_monk_elemental_resistance_ii(ch))
        dam_reduction += 5;
    }
    /* Elemental Attunement III adds +20 resistance per rank */
    if (!IS_NPC(ch))
      dam_reduction += get_monk_elemental_attunement_iii_rank(ch) * 20;
    /* Berserker Elemental Resistance */
    if (!IS_NPC(ch))
      dam_reduction += get_berserker_elemental_resistance(ch);
    break;
  case DAM_HOLY:
    if (HAS_FEAT(ch, FEAT_CELESTIAL_RESISTANCE))
      dam_reduction += 5;
    break;
  case DAM_ELECTRIC:
    if (HAS_FEAT(ch, FEAT_STORMCHILD))
      dam_reduction += 5;
    if (affected_by_spell(ch, SPELL_RESIST_ENERGY))
      dam_reduction += 3;
    if (affected_by_spell(ch, SPELL_PROTECTION_FROM_ENERGY))
      dam_reduction += get_char_affect_modifier(ch, SPELL_PROTECTION_FROM_ENERGY, APPLY_SPECIAL);
    if (HAS_FEAT(ch, FEAT_VAMPIRE_ENERGY_RESISTANCE) && CAN_USE_VAMPIRE_ABILITY(ch))
      dam_reduction += 10;
    if (HAS_FEAT(ch, FEAT_CELESTIAL_RESISTANCE))
      dam_reduction += 5;
    if (HAS_EVOLUTION(ch, EVOLUTION_CELESTIAL_APPEARANCE))
      dam_reduction += get_evolution_appearance_save_bonus(ch);
    /* Elemental Attunement I */
    if (!IS_NPC(ch))
      dam_reduction += get_monk_elemental_attunement_i_rank(ch);
    /* Elemental Resistance I & II */
    if (!IS_NPC(ch))
    {
      dam_reduction += get_monk_elemental_resistance_i_rank(ch) * 5;
      if (has_monk_elemental_resistance_ii(ch))
        dam_reduction += 5;
    }
    /* Elemental Attunement III adds +20 resistance per rank */
    if (!IS_NPC(ch))
      dam_reduction += get_monk_elemental_attunement_iii_rank(ch) * 20;
    /* Berserker Elemental Resistance */
    if (!IS_NPC(ch))
      dam_reduction += get_berserker_elemental_resistance(ch);
    /* Elemental Embodiment (Air) - immunity to electric and air */
    if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
        GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 3)
      dam_reduction += 999; /* Effective immunity */
    break;
  case DAM_UNHOLY:
    if (AFF_FLAGGED(ch, AFF_DEATH_WARD))
      dam_reduction += 10;
    break;
  case DAM_SLICE:
    /* Elemental Embodiment (Earth) - +10 resistance to slashing */
    if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
        GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 4)
      dam_reduction += 10;
    break;
  case DAM_PUNCTURE:
    /* Elemental Embodiment (Earth) - +10 resistance to piercing */
    if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
        GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 4)
      dam_reduction += 10;
    break;
  case DAM_FORCE:
    break;
  case DAM_SOUND:
    if (HAS_FEAT(ch, FEAT_STORMCHILD))
      dam_reduction += 5;
    if (affected_by_spell(ch, SPELL_PROTECTION_FROM_ENERGY))
      dam_reduction += get_char_affect_modifier(ch, SPELL_PROTECTION_FROM_ENERGY, APPLY_SPECIAL);
    break;
  case DAM_POISON:
    if (HAS_EVOLUTION(ch, EVOLUTION_UNDEAD_APPEARANCE))
      dam_reduction += get_evolution_appearance_save_bonus(ch);
    if (HAS_EVOLUTION(ch, EVOLUTION_CELESTIAL_APPEARANCE))
      dam_reduction += get_evolution_appearance_save_bonus(ch);
    if (HAS_EVOLUTION(ch, EVOLUTION_FIENDISH_APPEARANCE))
      dam_reduction += get_evolution_appearance_save_bonus(ch);
  case DAM_CELESTIAL_POISON:
    break;
  case DAM_DISEASE:
    if (HAS_EVOLUTION(ch, EVOLUTION_UNDEAD_APPEARANCE))
      dam_reduction += get_evolution_appearance_save_bonus(ch);
    if (HAS_EVOLUTION(ch, EVOLUTION_CELESTIAL_APPEARANCE))
      dam_reduction += get_evolution_appearance_save_bonus(ch);
    if (HAS_EVOLUTION(ch, EVOLUTION_FIENDISH_APPEARANCE))
      dam_reduction += get_evolution_appearance_save_bonus(ch);
    break;
  case DAM_NEGATIVE:
    if (AFF_FLAGGED(ch, AFF_DEATH_WARD))
      dam_reduction += 20;
    break;
  case DAM_ILLUSION:
    break;
  case DAM_MENTAL:
    break;
  case DAM_LIGHT:
    break;
  case DAM_ENERGY:
    if (affected_by_spell(ch, SPELL_RESIST_ENERGY))
      dam_reduction += 3;
    if (affected_by_spell(ch, SPELL_PROTECTION_FROM_ENERGY))
      dam_reduction += get_char_affect_modifier(ch, SPELL_PROTECTION_FROM_ENERGY, APPLY_SPECIAL);
    break;
  default:
    break;
  }

  dam_reduction += bloodline_energy_resistance(ch, dam_type);
  dam_reduction = MAX(dam_reduction, epic_eidolon_resistance(ch, dam_type));
  dam_reduction = MAX(dam_reduction,epic_destiny_undead_resistance(ch,dam_type));
  dam_reduction = MAX(dam_reduction,epic_destiny_energy_resistance(ch,dam_type));
  if (dam_type == DAM_FIRE && !IS_NPC(ch) && ch->player_specials &&
      ch->player_specials->saved.oracle_mystery == ORACLE_FLAME)
  {
    int level = CLASS_LEVEL(ch, CLASS_ORACLE), resistance = 0;
    if (ORACLE_HAS_FLAME_REVELATION(ch, ORACLE_FLAME_MOLTEN_SKIN))
      resistance = level >= 15 ? 20 : level >= 7 ? 10 : 5;
    if (level >= 20) resistance = MAX(resistance, 30);
    dam_reduction = MAX(dam_reduction, resistance);
  }
  if (dam_type == DAM_COLD && !IS_NPC(ch) && ch->player_specials &&
      ch->player_specials->saved.oracle_mystery == ORACLE_WAVES)
  {
    int level = CLASS_LEVEL(ch, CLASS_ORACLE), resistance = 0;
    if (ORACLE_HAS_WAVES_REVELATION(ch, ORACLE_WAVES_ICY_SKIN))
      resistance = level >= 15 ? 20 : level >= 7 ? 10 : 5;
    if (level >= 20) resistance = MAX(resistance, 30);
    dam_reduction = MAX(dam_reduction, resistance);
  }
  if (dam_type == DAM_ACID && !IS_NPC(ch) && ch->player_specials &&
      ch->player_specials->saved.oracle_mystery == ORACLE_STONE)
  {
    int level = CLASS_LEVEL(ch, CLASS_ORACLE), resistance = 0;
    if (ORACLE_HAS_STONE_REVELATION(ch, ORACLE_STONE_ACID))
      resistance = level >= 15 ? 20 : level >= 7 ? 10 : 5;
    if (level >= 20) resistance = MAX(resistance, 30);
    dam_reduction = MAX(dam_reduction, resistance);
  }
  if (dam_type == DAM_NEGATIVE && !IS_NPC(ch) && ch->player_specials)
    dam_reduction = MAX(dam_reduction, oracle_bones_negative_resistance(
      ch->player_specials->saved.oracle_mystery, CLASS_LEVEL(ch, CLASS_ORACLE),
      ch->player_specials->saved.oracle_revelations, ORACLE_MAX_REVELATIONS));
  return (MIN(MAX_ENERGY_ABSORB, dam_reduction));
}

// can return negative values, which indicates vulnerability (this is percent)
// dam_ defines are in spells.h
int compute_damtype_reduction(struct char_data *ch, int dam_type, struct char_data *attacker,
                              int w_type)
{
  int damtype_reduction = 0;

  legendary_foundations_refresh(ch);

  /* Psychic Sundering: take 10% more damage from all sources */
  if (affected_by_spell(ch, PERK_PSIONICIST_PSYCHIC_SUNDERING))
    damtype_reduction -= 10;

  /* Force of Nature: druid spells bypass damage resistance for elemental damage */
  if (attacker && !IS_NPC(attacker) && GET_CASTING_CLASS(attacker) == CLASS_DRUID &&
      has_druid_force_of_nature(attacker) &&
      (dam_type == DAM_FIRE || dam_type == DAM_COLD || dam_type == DAM_ELECTRIC ||
       dam_type == DAM_ACID))
  {
    return 0; /* bypass all damage resistance */
  }

  /* Bomb Craftsman: Elemental Bomb bypass */
  if (attacker && w_type == SKILL_BOMB_TOSS && has_alchemist_elemental_bomb(attacker) &&
      (dam_type == DAM_FIRE || dam_type == DAM_COLD || dam_type == DAM_ACID ||
       dam_type == DAM_ELECTRIC))
  {
    damtype_reduction =
        MAX(0, damtype_reduction - get_alchemist_elemental_bomb_bypass(attacker, dam_type));
  }

  /* base resistance */
  damtype_reduction += GET_RESISTANCES(ch, dam_type);

  /* universal bonsues */

  if (HAS_FEAT(ch, FEAT_DRACONIC_HERITAGE_POWER_OF_WYRMS) &&
      draconic_heritage_energy_types[GET_BLOODLINE_SUBTYPE(ch)] == dam_type)
  {
    damtype_reduction += 100; // full immunity
  }

  if (IS_LICH(ch) && !epic_destiny_undead_level(ch,DESTINY_LICH))
  {
    if (dam_type == DAM_COLD)
      damtype_reduction += 100; // full immunity
    if (dam_type == DAM_ELECTRIC)
      damtype_reduction += 100; // full immunity
  }

  if (HAS_FEAT(ch, FEAT_RAGE_RESISTANCE) && affected_by_spell(ch, SKILL_RAGE))
  {
    damtype_reduction += 15;
  }

  if (HAS_FEAT(ch, FEAT_RESISTANCE))
  {
    damtype_reduction += CLASS_LEVEL(ch, CLASS_CLERIC) / 6;
  }

  if (HAS_FEAT(ch, FEAT_DRACONIC_HERITAGE_DRAGON_RESISTANCES) &&
      draconic_heritage_energy_types[GET_BLOODLINE_SUBTYPE(ch)] == dam_type)
  {
    int draconic_level = get_effective_draconic_bloodline_level(ch);
    damtype_reduction += draconic_level >= 9 ? 10 : 5;
  }

  if (HAS_FEAT(ch, FEAT_DRAGONBORN_RESISTANCE) &&
      draconic_heritage_energy_types[GET_DRAGONBORN_ANCESTRY(ch)] == dam_type)
  {
    damtype_reduction += GET_LEVEL(ch) >= 9 ? 10 : 5;
  }

  /* Avatar of Elements - elemental immunity */
  if (affected_by_spell(ch, PERK_MONK_AVATAR_OF_ELEMENTS))
  {
    if (dam_type == DAM_FIRE || dam_type == DAM_COLD || dam_type == DAM_AIR ||
        dam_type == DAM_ELECTRIC || dam_type == DAM_EARTH || dam_type == DAM_WATER)
    {
      damtype_reduction += 100; // full immunity
    }
  }

  switch (dam_type)
  {
  case DAM_FIRE:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_HALF_TROLL)
      damtype_reduction += -50;
    if (!IS_NPC(ch) &&
        (GET_RACE(ch) == RACE_WHITE_DRAGON || GET_DISGUISE_RACE(ch) == RACE_WHITE_DRAGON))
      damtype_reduction += -50;
    if (HAS_FEAT(ch, FEAT_DRACONIC_PROTECTION) &&
        draconic_heritage_energy_types[GET_DRAGON_RIDER_DRAGON_TYPE(ch)] == DAM_FIRE)
      damtype_reduction += -50;
    if (affected_by_spell(ch, SPELL_ENDURE_ELEMENTS))
      damtype_reduction += 10;
    if (affected_by_spell(ch, SPELL_COLD_SHIELD))
      damtype_reduction += 50;
    if (is_judgement_possible(ch, FIGHTING(ch), INQ_JUDGEMENT_RESISTANCE))
      damtype_reduction += get_judgement_bonus(ch, INQ_JUDGEMENT_RESISTANCE);
    if (HAS_FEAT(ch, FEAT_TIEFLING_HELLISH_RESISTANCE))
      damtype_reduction += 10;

    if (HAS_FEAT(ch, FEAT_DOMAIN_FIRE_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 20)
      damtype_reduction += 50;
    else if (HAS_FEAT(ch, FEAT_DOMAIN_FIRE_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 12)
      damtype_reduction += 20;
    else if (HAS_FEAT(ch, FEAT_DOMAIN_FIRE_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 6)
      damtype_reduction += 10;

    /* npc vulnerabilities/strengths */
    if (GET_NPC_RACE(ch) == RACE_TYPE_ELEMENTAL && HAS_SUBRACE(ch, SUBRACE_FIRE))
      damtype_reduction += 100;
    if (IS_NPC(ch))
    {
      if (HAS_SUBRACE(ch, SUBRACE_FIRE))
        damtype_reduction += 50;
      if (HAS_SUBRACE(ch, SUBRACE_SWARM))
        damtype_reduction -= 50;
    }
    if (GET_RACE(ch) == RACE_RED_DRAGON || GET_DISGUISE_RACE(ch) == RACE_RED_DRAGON)
      damtype_reduction += 100;
    if (IS_EFREETI(ch))
      damtype_reduction += 100;

    if (HAS_EVOLUTION(ch, EVOLUTION_FIENDISH_APPEARANCE))
      damtype_reduction += get_evolution_appearance_save_bonus(ch);
    break;

  case DAM_COLD:

    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += -20;
    if (!IS_NPC(ch) &&
        (GET_RACE(ch) == RACE_RED_DRAGON || GET_DISGUISE_RACE(ch) == RACE_RED_DRAGON))
      damtype_reduction += -50;
    if (HAS_FEAT(ch, FEAT_DRACONIC_PROTECTION) &&
        draconic_heritage_energy_types[GET_DRAGON_RIDER_DRAGON_TYPE(ch)] == DAM_COLD)
      damtype_reduction += -50;
    if (IS_EFREETI(ch))
      damtype_reduction -= 50;
    if (affected_by_spell(ch, SPELL_ENDURE_ELEMENTS))
      damtype_reduction += 10;
    if (AFF_FLAGGED(ch, AFF_FSHIELD))
      damtype_reduction += 50;
    if (HAS_FEAT(ch, FEAT_DEATHS_GIFT))
    {
      if (CLASS_LEVEL(ch, CLASS_SORCERER) >= 9)
        damtype_reduction += 40;
      else
        damtype_reduction += 20;
    }
    if (HAS_FEAT(ch, FEAT_ONE_OF_US))
      damtype_reduction += 100;

    if (HAS_FEAT(ch, FEAT_DOMAIN_COLD_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 20)
      damtype_reduction += 50;
    else if (HAS_FEAT(ch, FEAT_DOMAIN_COLD_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 12)
      damtype_reduction += 20;
    else if (HAS_FEAT(ch, FEAT_DOMAIN_COLD_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 6)
      damtype_reduction += 10;

    if (HAS_FEAT(ch, FEAT_MOUNTAIN_BORN))
      damtype_reduction += 50;

    /* npc vulnerabilities/strengths */
    if (GET_NPC_RACE(ch) == RACE_TYPE_ELEMENTAL && HAS_SUBRACE(ch, SUBRACE_FIRE))
      damtype_reduction -= 100;
    if (IS_NPC(ch))
    {
      if (HAS_SUBRACE(ch, SUBRACE_FIRE))
        damtype_reduction -= 50;
      if (HAS_SUBRACE(ch, SUBRACE_REPTILIAN))
        damtype_reduction -= 25;
    }
    if (GET_RACE(ch) == RACE_WHITE_DRAGON || GET_DISGUISE_RACE(ch) == RACE_WHITE_DRAGON)
      damtype_reduction += 100;
    if (is_judgement_possible(ch, FIGHTING(ch), INQ_JUDGEMENT_RESISTANCE))
      damtype_reduction += get_judgement_bonus(ch, INQ_JUDGEMENT_RESISTANCE);
    break;

  case DAM_AIR:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (affected_by_spell(ch, SPELL_ENDURE_ELEMENTS))
      damtype_reduction += 10;

    /* npc vulnerabilities/strengths */
    if (GET_NPC_RACE(ch) == RACE_TYPE_ELEMENTAL && HAS_SUBRACE(ch, SUBRACE_AIR))
      damtype_reduction += 100;
    if (IS_NPC(ch))
    {
      if (HAS_SUBRACE(ch, SUBRACE_AIR))
        damtype_reduction += 50;
    }

    break;

  case DAM_EARTH:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (affected_by_spell(ch, SPELL_ENDURE_ELEMENTS))
      damtype_reduction += 10;
    if (affected_by_spell(ch, SPELL_ACID_SHEATH))
      damtype_reduction += 50;

    /* npc vulnerabilities/strengths */
    if (GET_NPC_RACE(ch) == RACE_TYPE_ELEMENTAL && HAS_SUBRACE(ch, SUBRACE_EARTH))
      damtype_reduction += 100;
    if (IS_NPC(ch))
    {
      if (HAS_SUBRACE(ch, SUBRACE_EARTH))
        damtype_reduction += 50;
    }

    break;

  case DAM_ACID:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_HALF_TROLL)
      damtype_reduction += -25;
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_CRYSTAL_DWARF)
      damtype_reduction += 10;
    if (affected_by_spell(ch, SPELL_ENDURE_ELEMENTS))
      damtype_reduction += 10;
    if (HAS_FEAT(ch, FEAT_DRACONIC_PROTECTION) &&
        draconic_heritage_energy_types[GET_DRAGON_RIDER_DRAGON_TYPE(ch)] == DAM_ACID)
      damtype_reduction += -50;

    if (HAS_FEAT(ch, FEAT_DOMAIN_ACID_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 20)
      damtype_reduction += 50;
    else if (HAS_FEAT(ch, FEAT_DOMAIN_ACID_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 12)
      damtype_reduction += 20;
    else if (HAS_FEAT(ch, FEAT_DOMAIN_ACID_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 6)
      damtype_reduction += 10;

    /* npc vulnerabilities/strengths */
    if (GET_NPC_RACE(ch) == RACE_TYPE_ELEMENTAL && HAS_SUBRACE(ch, SUBRACE_EARTH))
      damtype_reduction += 50;
    if (IS_NPC(ch))
    {
      if (HAS_SUBRACE(ch, SUBRACE_EARTH))
        damtype_reduction += 25;
    }
    if (GET_RACE(ch) == RACE_BLACK_DRAGON || GET_DISGUISE_RACE(ch) == RACE_BLACK_DRAGON)
      damtype_reduction += 100;
    if (is_judgement_possible(ch, FIGHTING(ch), INQ_JUDGEMENT_RESISTANCE))
      damtype_reduction += get_judgement_bonus(ch, INQ_JUDGEMENT_RESISTANCE);
    if (HAS_EVOLUTION(ch, EVOLUTION_FIENDISH_APPEARANCE))
      damtype_reduction += get_evolution_appearance_save_bonus(ch);
    break;

  case DAM_HOLY:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
      if (GET_NPC_RACE(ch) == RACE_TYPE_UNDEAD)
        damtype_reduction -= 50;
      if (HAS_SUBRACE(ch, SUBRACE_ANGEL))
        damtype_reduction += 50;
      if (HAS_SUBRACE(ch, SUBRACE_ARCHON))
        damtype_reduction += 50;
      if (HAS_SUBRACE(ch, SUBRACE_EVIL))
        damtype_reduction -= 50;
      if (HAS_SUBRACE(ch, SUBRACE_GOOD))
        damtype_reduction += 50;
    }

    break;

  case DAM_ELECTRIC:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (affected_by_spell(ch, SPELL_ENDURE_ELEMENTS))
      damtype_reduction += 10;
    if (HAS_FEAT(ch, FEAT_DRACONIC_PROTECTION) &&
        draconic_heritage_energy_types[GET_DRAGON_RIDER_DRAGON_TYPE(ch)] == DAM_ELECTRIC)
      damtype_reduction += -50;
    if (HAS_FEAT(ch, FEAT_DOMAIN_ELECTRIC_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 20)
      damtype_reduction += 50;
    else if (HAS_FEAT(ch, FEAT_DOMAIN_ELECTRIC_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 12)
      damtype_reduction += 20;
    else if (HAS_FEAT(ch, FEAT_DOMAIN_ELECTRIC_RESIST) && CLASS_LEVEL(ch, CLASS_CLERIC) >= 6)
      damtype_reduction += 10;

    /* npc vulnerabilities/strengths */
    if (GET_NPC_RACE(ch) == RACE_TYPE_ELEMENTAL && HAS_SUBRACE(ch, SUBRACE_WATER))
      damtype_reduction -= 100;
    if (IS_NPC(ch))
    {
      if (HAS_SUBRACE(ch, SUBRACE_WATER))
        damtype_reduction -= 50;
    }
    if (GET_RACE(ch) == RACE_BLUE_DRAGON || GET_DISGUISE_RACE(ch) == RACE_BLUE_DRAGON)
      damtype_reduction += 100;
    if (is_judgement_possible(ch, FIGHTING(ch), INQ_JUDGEMENT_RESISTANCE))
      damtype_reduction += get_judgement_bonus(ch, INQ_JUDGEMENT_RESISTANCE);

    if (HAS_EVOLUTION(ch, EVOLUTION_CELESTIAL_APPEARANCE))
      damtype_reduction += get_evolution_appearance_save_bonus(ch);
    break;

  case DAM_UNHOLY:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
      if (GET_NPC_RACE(ch) == RACE_TYPE_UNDEAD)
        damtype_reduction += 75;
      if (HAS_SUBRACE(ch, SUBRACE_ANGEL))
        damtype_reduction -= 50;
      if (HAS_SUBRACE(ch, SUBRACE_ARCHON))
        damtype_reduction -= 50;
      if (HAS_SUBRACE(ch, SUBRACE_EVIL))
        damtype_reduction += 50;
      if (HAS_SUBRACE(ch, SUBRACE_GOOD))
        damtype_reduction -= 50;
    }

    break;

  case DAM_SLASHING:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (HAS_DRAGON_BOND_ABIL(ch, 7, DRAGON_BOND_CHAMPION))
      damtype_reduction += 10;
    if (HAS_SUBRACE(ch, SUBRACE_SWARM))
      damtype_reduction += 50;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
    }

    break;

  case DAM_PIERCING:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_CRYSTAL_DWARF)
      damtype_reduction += 10;
    if (HAS_DRAGON_BOND_ABIL(ch, 7, DRAGON_BOND_CHAMPION))
      damtype_reduction += 10;
    if (HAS_SUBRACE(ch, SUBRACE_SWARM))
      damtype_reduction += 50;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
    }

    break;

  case DAM_BLUDGEON:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (HAS_DRAGON_BOND_ABIL(ch, 7, DRAGON_BOND_CHAMPION))
      damtype_reduction += 10;
    /* Elemental Embodiment (Earth) - +10 resistance to bludgeoning */
    if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
        GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 4)
      damtype_reduction += 10;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
    }

    break;

  case DAM_SOUND:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
      if (GET_NPC_RACE(ch) == RACE_TYPE_OOZE)
        damtype_reduction += 50;
    }

    if (is_judgement_possible(ch, FIGHTING(ch), INQ_JUDGEMENT_RESISTANCE))
      damtype_reduction += get_judgement_bonus(ch, INQ_JUDGEMENT_RESISTANCE);

    break;

  case DAM_POISON:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_CRYSTAL_DWARF)
      damtype_reduction += 10;
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_HALF_TROLL)
      damtype_reduction += 25;
    if (HAS_FEAT(ch, FEAT_STOUT_RESILIENCE))
      damtype_reduction += 50;
    if (HAS_FEAT(ch, FEAT_GRUBBY))
      damtype_reduction += 50;
    if (HAS_REAL_FEAT(ch, FEAT_ESSENCE_OF_UNDEATH))
      damtype_reduction += 100;
    if (HAS_EVOLUTION(ch, EVOLUTION_UNDEAD_APPEARANCE))
      damtype_reduction += get_evolution_appearance_save_bonus(ch);
    if (HAS_EVOLUTION(ch, EVOLUTION_CELESTIAL_APPEARANCE))
      damtype_reduction += get_evolution_appearance_save_bonus(ch);
    if (HAS_EVOLUTION(ch, EVOLUTION_FIENDISH_APPEARANCE))
      damtype_reduction += get_evolution_appearance_save_bonus(ch);
    if (HAS_FEAT(ch, FEAT_DRACONIC_PROTECTION) &&
        draconic_heritage_energy_types[GET_DRAGON_RIDER_DRAGON_TYPE(ch)] == DAM_POISON)
      damtype_reduction += -50;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
      if (GET_NPC_RACE(ch) == RACE_TYPE_CONSTRUCT)
        damtype_reduction += 50;
      if (GET_NPC_RACE(ch) == RACE_TYPE_PLANT)
        damtype_reduction += 50;
      if (GET_NPC_RACE(ch) == RACE_TYPE_OUTSIDER && IS_EVIL(ch))
        damtype_reduction += 75;
      if (GET_NPC_RACE(ch) == RACE_TYPE_UNDEAD)
        damtype_reduction += 75;
    }
    if (GET_RACE(ch) == RACE_GREEN_DRAGON || GET_DISGUISE_RACE(ch) == RACE_GREEN_DRAGON)
      damtype_reduction += 100;
    if (affected_by_spell(ch, SPELL_PANACEA) || HAS_FEAT(ch, FEAT_POISON_IMMUNITY) ||
        HAS_FEAT(ch, FEAT_SOUL_OF_THE_FEY))
      damtype_reduction += 100;
    break;

  case DAM_CELESTIAL_POISON:
    // celestial poisons are not resisted by undead or evil outsiders

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
      if (GET_NPC_RACE(ch) == RACE_TYPE_CONSTRUCT)
        damtype_reduction += 50;
      if (GET_NPC_RACE(ch) == RACE_TYPE_PLANT)
        damtype_reduction += 50;
    }

    break;

  case DAM_DISEASE:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_CRYSTAL_DWARF)
      damtype_reduction += 10;
    if (HAS_FEAT(ch, FEAT_STRONG_AGAINST_DISEASE))
      damtype_reduction += 50;
    if (HAS_FEAT(ch, FEAT_GRUBBY))
      damtype_reduction += 50;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
      if (GET_NPC_RACE(ch) == RACE_TYPE_CONSTRUCT)
        damtype_reduction += 50;
      if (GET_NPC_RACE(ch) == RACE_TYPE_UNDEAD)
        damtype_reduction += 50;
    }

    if (HAS_EVOLUTION(ch, EVOLUTION_UNDEAD_APPEARANCE))
      damtype_reduction += get_evolution_appearance_save_bonus(ch);
    if (HAS_EVOLUTION(ch, EVOLUTION_CELESTIAL_APPEARANCE))
      damtype_reduction += get_evolution_appearance_save_bonus(ch);
    if (HAS_EVOLUTION(ch, EVOLUTION_FIENDISH_APPEARANCE))
      damtype_reduction += get_evolution_appearance_save_bonus(ch);

    break;

  case DAM_NEGATIVE:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_TIMELESS_BODY))
      damtype_reduction += 25;
    //      if (AFF_FLAGGED(ch, AFF_SHADOW_SHIELD))
    //        damtype_reduction += 100;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
      if (GET_NPC_RACE(ch) == RACE_TYPE_CONSTRUCT)
        damtype_reduction += 50;
      if (GET_NPC_RACE(ch) == RACE_TYPE_UNDEAD)
        damtype_reduction += 75;
      if (HAS_SUBRACE(ch, SUBRACE_ANGEL))
        damtype_reduction -= 25;
      if (HAS_SUBRACE(ch, SUBRACE_ARCHON))
        damtype_reduction -= 25;
    }

    break;

  case DAM_ILLUSION:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
      if (GET_NPC_RACE(ch) == RACE_TYPE_CONSTRUCT)
        damtype_reduction += 50;
      if (GET_NPC_RACE(ch) == RACE_TYPE_OOZE)
        damtype_reduction += 50;
      if (GET_NPC_RACE(ch) == RACE_TYPE_PLANT)
        damtype_reduction += 50;
      if (GET_NPC_RACE(ch) == RACE_TYPE_UNDEAD)
        damtype_reduction += 50;
    }

    break;

  case DAM_MENTAL:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
      if (GET_NPC_RACE(ch) == RACE_TYPE_CONSTRUCT)
        damtype_reduction += 50;
      if (GET_NPC_RACE(ch) == RACE_TYPE_UNDEAD)
        damtype_reduction += 50;
    }

    break;

  case DAM_LIGHT:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
      if (GET_NPC_RACE(ch) == RACE_TYPE_UNDEAD)
        damtype_reduction -= 25;
    }

    break;

  case DAM_ENERGY:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (affected_by_spell(ch, SPELL_ENDURE_ELEMENTS))
      damtype_reduction += 10;

    /* npc vulnerabilities/strengths */
    if (IS_NPC(ch))
    {
    }

    break;

  case DAM_WATER:
    if (!IS_NPC(ch) && GET_RACE(ch) == RACE_TRELUX)
      damtype_reduction += 20;
    if (affected_by_spell(ch, SPELL_ENDURE_ELEMENTS))
      damtype_reduction += 10;
    /* Elemental Embodiment (Water) - immunity to water */
    if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
        GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 2)
      damtype_reduction += 999; /* Effective immunity */

    /* npc vulnerabilities/strengths */
    if (GET_NPC_RACE(ch) == RACE_TYPE_ELEMENTAL && HAS_SUBRACE(ch, SUBRACE_WATER))
      damtype_reduction += 100;
    if (IS_NPC(ch))
    {
      if (HAS_SUBRACE(ch, SUBRACE_WATER))
        damtype_reduction += 50;
    }

    break;

  default:
    break;
  }

  /* Warlock Blast Mastery: Eldritch Blast ignores 50% of damage resistance */
  if (attacker && !IS_NPC(attacker) && has_warlock_blast_mastery(attacker))
  {
    /* Check if the attack is an Eldritch Blast variant */
    if (w_type == WARLOCK_ELDRITCH_BLAST || w_type == WARLOCK_CRITICAL_ELDRITCH_BLAST ||
        w_type == WARLOCK_ELDRITCH_SPEAR || w_type == WARLOCK_ELDRITCH_CHAIN ||
        w_type == WARLOCK_ELDRITCH_CONE || w_type == WARLOCK_ELDRITCH_DOOM ||
        w_type == WARLOCK_HIDEOUS_BLOW)
    {
      damtype_reduction = (int)(damtype_reduction * 0.5);
    }
  }

  if (bloodline_energy_immunity(ch, dam_type))
    damtype_reduction = MAX(100, damtype_reduction);

  if(epic_destiny_undead_level(ch,DESTINY_LICH)>=8 && (dam_type==DAM_COLD || dam_type==DAM_ELECTRIC))
    damtype_reduction=MAX(100,damtype_reduction);

  /* caps */
  if (damtype_reduction < -999)
    damtype_reduction = -999; /* 10x vulnerability? */
  if (damtype_reduction > 100)
    damtype_reduction = 100; /* complete resistance */

  return damtype_reduction;
}

int compute_damage_reduction(struct char_data *ch, int dam_type)
{
  return compute_damage_reduction_full(ch, dam_type, false);
}

/* this is straight damage reduction, applies to ALL attacks
 (not melee exclusive damage reduction) */
int compute_damage_reduction_full(struct char_data *ch, int dam_type, bool display)
{
  int damage_reduction = 0;

  if (affected_by_spell(ch, RACIAL_ABILITY_CRYSTAL_BODY))
  {
    damage_reduction += 3;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Crystal Body", 3);
  }

  //  if (CLASS_LEVEL(ch, CLASS_BERSERKER))
  //    damage_reduction += CLASS_LEVEL(ch, CLASS_BERSERKER) / 4;

  //  if (AFF_FLAGGED(ch, AFF_SHADOW_SHIELD))
  //    damage_reduction += 12;
  if (HAS_FEAT(ch, FEAT_WARLOCK_DR))
  {
    damage_reduction +=
        HAS_FEAT(ch, FEAT_WARLOCK_DR); /* temporary mechanic until we upgrade this system */
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Warlock DR", HAS_FEAT(ch, FEAT_WARLOCK_DR));
  }

  /* temporary mechanic until we upgrade this system */
  if (HAS_FEAT(ch, FEAT_PERFECT_SELF))
  {
    damage_reduction += 3;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Perfect Self", 3);
  }

  /* temporary mechanic until we upgrade this system */
  if (HAS_FEAT(ch, FEAT_SOUL_OF_THE_FEY))
  {
    damage_reduction += 3;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Soul of the Fey", 3);
  }

  if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_RP_HEAVY_SHRUG) && affected_by_spell(ch, SKILL_RAGE))
  {
    damage_reduction += 3;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Raging: Heavy Shrug", 3);
  }

  if (FIGHTING(ch) && affected_by_spell(ch, SKILL_RAGE) && HAS_FEAT(ch, FEAT_MIGHTY_RAGE))
  {
    damage_reduction += 3;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Raging: Mighty Rage", 3);
  }

  /* Berserker Damage Reduction perks */
  if (!IS_NPC(ch))
  {
    int berserker_dr = get_berserker_damage_reduction(ch);
    int berserker_dr_3 = get_berserker_damage_reduction_3(ch);
    int savage_defiance_dr = get_berserker_savage_defiance_dr(ch);
    int unstoppable_dr = get_berserker_unstoppable_dr(ch);

    if (berserker_dr > 0)
    {
      damage_reduction += berserker_dr;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Damage Reduction I & II", berserker_dr);
    }

    if (berserker_dr_3 > 0)
    {
      damage_reduction += berserker_dr_3;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Damage Reduction III", berserker_dr_3);
    }

    if (savage_defiance_dr > 0)
    {
      damage_reduction += savage_defiance_dr;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Savage Defiance (Raging)", savage_defiance_dr);
    }

    if (unstoppable_dr > 0)
    {
      damage_reduction += unstoppable_dr;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Unstoppable (Raging)", unstoppable_dr);
    }
  }

  if (HAS_FEAT(ch, FEAT_IMMOBILE_DEFENSE) && affected_by_spell(ch, SKILL_DEFENSIVE_STANCE))
  {
    damage_reduction += 1;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Defensive Stance", 1);
  }

  /* Blackguard: Dark Aegis grants DR while not flat-footed */
  if (!IS_NPC(ch))
  {
    int dark_aegis_dr = get_blackguard_dark_aegis_dr(ch);
    if (dark_aegis_dr > 0 && !AFF_FLAGGED(ch, AFF_FLAT_FOOTED))
    {
      damage_reduction += dark_aegis_dr;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Dark Aegis", dark_aegis_dr);
    }

    /* Blackguard: Resilient Corruption stacking DR */
    int corruption_dr = get_blackguard_resilient_corruption_dr(ch);
    if (corruption_dr > 0)
    {
      damage_reduction += corruption_dr;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Resilient Corruption", corruption_dr);
    }
  }

  /* Defensive Stance perk */
  if (has_perk_active(ch, PERK_FIGHTER_DEFENSIVE_STANCE))
  {
    int dr_amount = 2;

    /* Check for Immovable Object first (highest DR) */
    if (has_perk_active(ch, PERK_FIGHTER_IMMOVABLE_OBJECT))
    {
      dr_amount = 6;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Immovable Object", 6);
    }
    /* Check for Improved Damage Reduction */
    else if (has_perk(ch, PERK_FIGHTER_IMPROVED_DAMAGE_REDUCTION))
    {
      dr_amount = 4;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Improved Damage Reduction", 4);
    }
    else
    {
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Defensive Stance Perk", 2);
    }

    damage_reduction += dr_amount;
  }

  if (HAS_FEAT(ch, FEAT_ARMOR_MASTERY) && (GET_EQ(ch, WEAR_BODY) || GET_EQ(ch, WEAR_SHIELD)))
  {
    damage_reduction += 5;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Armor Mastery", 5);
  }

  /* armor specialization, doesn't stack */
  if (HAS_FEAT(ch, FEAT_ARMOR_SPECIALIZATION_HEAVY) &&
      compute_gear_armor_type(ch) == ARMOR_TYPE_HEAVY)
  {
    damage_reduction += 2;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Heavy Armor Specialization", 2);
  }
  else if (HAS_FEAT(ch, FEAT_ARMOR_SPECIALIZATION_MEDIUM) &&
           compute_gear_armor_type(ch) == ARMOR_TYPE_MEDIUM)
  {
    damage_reduction += 2;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Medium Armor Specialization", 2);
  }
  else if (HAS_FEAT(ch, FEAT_ARMOR_SPECIALIZATION_LIGHT) &&
           compute_gear_armor_type(ch) == ARMOR_TYPE_LIGHT)
  {
    damage_reduction += 2;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Light Armor Specialization", 2);
  }

  /* this is now in the new system, study sets it up */
  // if (HAS_FEAT(ch, FEAT_DAMAGE_REDUCTION))
  // damage_reduction += HAS_FEAT(ch, FEAT_DAMAGE_REDUCTION) * 3;

  if (HAS_FEAT(ch, FEAT_SHRUG_DAMAGE))
  {
    damage_reduction += HAS_FEAT(ch, FEAT_SHRUG_DAMAGE);
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Shrug Damage", HAS_FEAT(ch, FEAT_SHRUG_DAMAGE));
  }

  /* Elemental Embodiment DR bonuses */
  if (!IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0)
  {
    if (GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 2) /* Water: 3/- DR */
    {
      damage_reduction += 3;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Elemental Embodiment (Water)", 3);
    }
    else if (GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 4) /* Earth: 5/- DR */
    {
      damage_reduction += 5;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Elemental Embodiment (Earth)", 5);
    }
  }

  /* Inquisitor: Legendary Resilience - 5/- DR */
  if (!IS_NPC(ch) && has_inquisitor_legendary_resilience(ch))
  {
    damage_reduction += 5;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Legendary Resilience", 5);
  }

  /* Encased in Ice provides DR 5/- */
  if (AFF_FLAGGED(ch, AFF_ENCASED_IN_ICE))
  {
    damage_reduction += 5;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Encased in Ice", 5);
  }

  if (affected_by_spell(ch, SPELL_EPIC_MAGE_ARMOR))
  {
    damage_reduction += 6;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Epic Mage Armor", 2);
  }

  if (IS_IRON_GOLEM(ch))
  {
    damage_reduction += 10;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Iron Golem Bonus", 10);
  }
  if (IS_PIXIE(ch) || HAS_FEAT(ch, FEAT_FAE_RESISTANCE))
  {
    damage_reduction += 10;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Fey Resistance", 10);
  }
  if (IS_DRAGON(ch))
  {
    damage_reduction += 5;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Dragon Bonus", 5);
  }
  if (IS_LICH(ch) && !epic_destiny_undead_level(ch,DESTINY_LICH))
  {
    damage_reduction += 4;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Lich Bonus", 4);
  }

  if (IS_VAMPIRE(ch) && !epic_destiny_undead_level(ch,DESTINY_VAMPIRE) && !IN_SUNLIGHT(ch))
  {
    damage_reduction += 10;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Vampire Bonus", 10);
  }

  if (HAS_FEAT(ch, FEAT_ONE_OF_US))
  {
    damage_reduction += 5;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "One of Us", 5);
  }

  else if (HAS_FEAT(ch, FEAT_DEATHS_GIFT))
  {
    if (CLASS_LEVEL(ch, CLASS_SORCERER) >= 9)
      damage_reduction += 2;
    else
      damage_reduction += 1;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Death's Gift",
                   CLASS_LEVEL(ch, CLASS_SORCERER) >= 9 ? 2 : 1);
  }

  if (HAS_FEAT(ch, FEAT_AURA_OF_DEPRAVITY))
  {
    damage_reduction += 1;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Aura of Depravity", 1);
  }

  if (HAS_FEAT(ch, FEAT_AURA_OF_RIGHTEOUSNESS))
  {
    damage_reduction += 1;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Aura of Righteousness", 1);
  }

  if (HAS_FEAT(ch, FEAT_HOLY_WARRIOR))
  {
    damage_reduction += 2;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Holy Warrior", 2);
  }

  if (HAS_FEAT(ch, FEAT_HOLY_CHAMPION))
  {
    damage_reduction += 2;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Holy Champion", 2);
  }

  if (HAS_FEAT(ch, FEAT_UNHOLY_WARRIOR))
  {
    damage_reduction += 2;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Unholy Warrior", 2);
  }

  if (HAS_FEAT(ch, FEAT_UNHOLY_CHAMPION))
  {
    damage_reduction += 2;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Unholy Champion", 2);
  }

  if (IS_SHADOW_CONDITIONS(ch) && HAS_FEAT(ch, FEAT_SHADOW_MASTER))
  {
    damage_reduction += 5;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Shadow Master", 5);
  }

  if (GET_EQ(ch, WEAR_BODY) && GET_OBJ_TYPE(GET_EQ(ch, WEAR_BODY)) == ITEM_ARMOR &&
      ((GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_BODY)) == MATERIAL_DRAGONHIDE) ||
       (GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_BODY)) == MATERIAL_DRAGONSCALE) ||
       (GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_BODY)) == MATERIAL_DRAGONBONE)))
  {
    damage_reduction += 1;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Dragonskin Chest Armor", 1);
  }
  if (GET_EQ(ch, WEAR_HEAD) && GET_OBJ_TYPE(GET_EQ(ch, WEAR_HEAD)) == ITEM_ARMOR &&
      ((GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_HEAD)) == MATERIAL_DRAGONHIDE) ||
       (GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_HEAD)) == MATERIAL_DRAGONSCALE) ||
       (GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_HEAD)) == MATERIAL_DRAGONBONE)))
  {
    damage_reduction += 1;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Dragonskin Head Armor", 1);
  }
  if (GET_EQ(ch, WEAR_ARMS) && GET_OBJ_TYPE(GET_EQ(ch, WEAR_ARMS)) == ITEM_ARMOR &&
      ((GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_ARMS)) == MATERIAL_DRAGONHIDE) ||
       (GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_ARMS)) == MATERIAL_DRAGONSCALE) ||
       (GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_ARMS)) == MATERIAL_DRAGONBONE)))
  {
    damage_reduction += 1;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Dragonskin Arms Armor", 1);
  }
  if (GET_EQ(ch, WEAR_LEGS) && GET_OBJ_TYPE(GET_EQ(ch, WEAR_LEGS)) == ITEM_ARMOR &&
      ((GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_LEGS)) == MATERIAL_DRAGONHIDE) ||
       (GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_LEGS)) == MATERIAL_DRAGONSCALE) ||
       (GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_LEGS)) == MATERIAL_DRAGONBONE)))
  {
    damage_reduction += 1;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Dragonskin Leg Armor", 1);
  }
  if (GET_EQ(ch, WEAR_SHIELD) && GET_OBJ_TYPE(GET_EQ(ch, WEAR_SHIELD)) == ITEM_ARMOR &&
      ((GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_SHIELD)) == MATERIAL_DRAGONHIDE) ||
       (GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_SHIELD)) == MATERIAL_DRAGONSCALE) ||
       (GET_OBJ_MATERIAL(GET_EQ(ch, WEAR_SHIELD)) == MATERIAL_DRAGONBONE)))
  {
    damage_reduction += 1;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Dragonskin Shield", 1);
  }

  if (is_judgement_possible(ch, FIGHTING(ch), INQ_JUDGEMENT_RESILIENCY))
  {
    damage_reduction += get_judgement_bonus(ch, INQ_JUDGEMENT_RESILIENCY);
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Resiliency Judgement",
                   get_judgement_bonus(ch, INQ_JUDGEMENT_RESILIENCY));
  }

  if (HAS_EVOLUTION(ch, EVOLUTION_DAMAGE_REDUCTION))
  {
    damage_reduction += HAS_EVOLUTION(ch, EVOLUTION_DAMAGE_REDUCTION) * 3;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Evolution(Damage Reduction)",
                   HAS_EVOLUTION(ch, EVOLUTION_DAMAGE_REDUCTION) * 3);
  }

  if (GET_DR_MOD(ch) != 0)
  {
    damage_reduction += GET_DR_MOD(ch);
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Misc (Gear, Spells, Etc.)", GET_DR_MOD(ch));
  }

  /* Raging Defender - double DR when hit by crit or sneak attack */
  if (!IS_NPC(ch) && has_berserker_raging_defender(ch) &&
      (HIT_BY_CRITICAL(ch) || HIT_BY_SNEAK_ATTACK(ch)))
  {
    int raging_defender_bonus = damage_reduction; /* Double the current DR */
    damage_reduction += raging_defender_bonus;
    if (display)
      send_to_char(ch, "%-30s: %d\r\n", "Raging Defender (Doubled)", raging_defender_bonus);
  }

  /* Summon Resilience: Summoned creatures gain DR 5/- per rank */
  if (IS_NPC(ch) && ch->master && !IS_NPC(ch->master))
  {
    int summon_resilience_dr = get_summoner_summon_resilience_dr(ch->master);
    if (summon_resilience_dr > 0)
    {
      damage_reduction += summon_resilience_dr;
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Summon Resilience", summon_resilience_dr);
    }
  }

  /* ---------------------------------------- */

  int damage_reduction_bonuses_nonstacking[NUM_BONUS_TYPES];
  int damage_reduction_bonuses_stacking[NUM_BONUS_TYPES];
  int total_bonus = 0;
  int i = 0, j = 0, k = 0;
  struct obj_data *obj = NULL;

  for (i = 0; i < NUM_BONUS_TYPES; i++)
  {
    damage_reduction_bonuses_nonstacking[i] = 0;
    damage_reduction_bonuses_stacking[i] = 0;
  }

  for (i = 0; i < NUM_BONUS_TYPES; i++)
  {
    for (j = 0; j < NUM_WEARS; j++)
    {
      if ((obj = GET_EQ(ch, j)))
      {
        for (k = 0; k < MAX_OBJ_AFFECT; k++)
        {
          if (obj->affected[k].location == APPLY_DR && obj->affected[k].bonus_type == i)
          {
            if (i != BONUS_TYPE_UNIVERSAL && obj->affected[k].modifier > 0 &&
                obj->affected[k].modifier > damage_reduction_bonuses_nonstacking[i])
              damage_reduction_bonuses_nonstacking[i] = obj->affected[k].modifier;
            else
              damage_reduction_bonuses_stacking[i] += obj->affected[k].modifier;
          }
        }
      }
    }
  }

  for (i = 0; i < NUM_BONUS_TYPES; i++)
  {
    total_bonus += damage_reduction_bonuses_nonstacking[i];
    total_bonus += damage_reduction_bonuses_stacking[i];
  }

  damage_reduction += total_bonus;
  if (display)
    send_to_char(ch, "%-30s: %d\r\n", "Worn Equipment", total_bonus);

  /* ---------------------------------------- */

  struct affected_type *aff;

  for (i = 0; i < NUM_BONUS_TYPES; i++)
  {
    damage_reduction_bonuses_nonstacking[i] = 0;
    damage_reduction_bonuses_stacking[i] = 0;
  }

  total_bonus = 0;

  for (i = 0; i < NUM_BONUS_TYPES; i++)
  {
    for (aff = ch->affected; aff; aff = aff->next)
    {
      if (aff->location == APPLY_DR && aff->bonus_type == i)
      {
        if (i != BONUS_TYPE_UNIVERSAL && aff->modifier > 0 &&
            aff->modifier > damage_reduction_bonuses_nonstacking[i])
          damage_reduction_bonuses_nonstacking[i] = aff->modifier;
        else
          damage_reduction_bonuses_stacking[i] += aff->modifier;
      }
    }
  }

  for (i = 0; i < NUM_BONUS_TYPES; i++)
  {
    total_bonus += damage_reduction_bonuses_nonstacking[i];
    total_bonus += damage_reduction_bonuses_stacking[i];
  }

  damage_reduction += total_bonus;
  if (display)
    send_to_char(ch, "%-30s: %d\r\n", "Misc Affects", total_bonus);

  // damage reduction cap is 25 for players
  if (!IS_NPC(ch))
  {
    if (damage_reduction > MAX_DAM_REDUC)
    {
      damage_reduction = MIN(MAX_DAM_REDUC, damage_reduction);
      if (display)
        send_to_char(ch, "%-30s: %d\r\n", "Damage Reduction Capped At", MAX_DAM_REDUC);
    }
  }


  if (affected_by_spell(ch, AFFECT_EPIC_RUIN))
  {
    damage_reduction = MAX(0, damage_reduction - 10);
    if (display)
      send_to_char(ch, "%-30s: -10\r\n", "Greater Ruin: fractured defenses");
  }
  if (display)
    send_to_char(ch, "\tC%-30s: %d\tn\r\n", "Final Damage Reduction:", damage_reduction);

  /* Clear Raging Defender flags after DR calculation */
  HIT_BY_CRITICAL(ch) = FALSE;
  HIT_BY_SNEAK_ATTACK(ch) = FALSE;
  return damage_reduction;
}

/* this is straight avoidance percentage, applies to ALL attacks
 (not exclusive to just melee attacks) */
int compute_concealment(struct char_data *ch, struct char_data *attacker)
{
  int concealment = 0;
  int concealment_cap = 0; /* vanish can push you over */

  if (attacker && can_blindsight_creature(attacker,ch))
  {
    if (AFF_FLAGGED(ch, AFF_BLINKING))
    {
      int blink_concealment = 50;
      bool can_see_invis = can_see_invisible_creatures(attacker);
      bool can_strike_ethereal = can_strike_ethereal_creatures(attacker);

      if (can_see_invis && can_strike_ethereal)
        blink_concealment = 0;
      else if (can_see_invis || can_strike_ethereal)
        blink_concealment = 20;

      return bloodline_reduce_concealment(attacker, MIN(MAX_CONCEAL, blink_concealment));
    }

    return 0;
  }

  if (attacker && !CAN_SEE(attacker, ch))
    concealment += 50;

  /* these shouldn't stack, should be sorted from top to bottom by highest concealment % */
  if (AFF_FLAGGED(ch, AFF_DISPLACE) || affected_by_spell(ch, AFFECT_SHADOW_WELL))
    concealment += 50;
  else if (HAS_EVOLUTION(ch, EVOLUTION_SHADOW_BLEND) && !room_is_daylit(IN_ROOM(ch)))
  {
    if (HAS_EVOLUTION(ch, EVOLUTION_SHADOW_FORM))
      concealment += 50;
    else
      concealment += 20;
  }
  else if (AFF_FLAGGED(ch, AFF_BLINKING))
  {
    int blink_concealment = 50;
    bool can_see_invis = (attacker != NULL) && can_see_invisible_creatures(attacker);
    bool can_strike_ethereal = (attacker != NULL) && can_strike_ethereal_creatures(attacker);

    if (can_see_invis && can_strike_ethereal)
      blink_concealment = 0;
    else if (can_see_invis || can_strike_ethereal)
      blink_concealment = 20;

    concealment += blink_concealment;
  }
  else if (
      affected_by_spell(
          ch,
          PSIONIC_CONCEALING_AMORPHA)) // this is here to prevent overpowered combinations of buffs
    concealment += 20;
  else if (affected_by_spell(ch, WARLOCK_ENTROPIC_WARDING))
    concealment += 20;
  else if (AFF_FLAGGED(ch, AFF_BLUR) ||
           (ch->char_specials.oracle_spirit_walk_until > time(NULL) &&
            ORACLE_HAS_BONES_REVELATION(ch, ORACLE_BONES_SPIRIT_WALK)))
    concealment += 20;

  if (!bloodline_sees_weather(attacker) && !(attacker && IS_NPC(attacker) && attacker->monster_senses[15] &&
      IN_ROOM(attacker)==IN_ROOM(ch) && combat_distance(attacker,ch)<=attacker->monster_senses[15]))
  {
    if (ROOM_AFFECTED(IN_ROOM(ch), RAFF_OBSCURING_MIST))
      concealment += 20;
    if (ROOM_AFFECTED(IN_ROOM(ch), RAFF_FOG_CLOUD))
      concealment += 50;
    if (ROOM_AFFECTED(IN_ROOM(ch), RAFF_SOLID_FOG))
      concealment += 50;
  }
  if (HAS_FEAT(ch, FEAT_OUTSIDER))
    concealment += 15;
  if (HAS_FEAT(ch, FEAT_SELF_CONCEALMENT))
    concealment += HAS_FEAT(ch, FEAT_SELF_CONCEALMENT) * 10;

  if (has_perk(ch, PERK_MONK_SHADOW_FADE))
  {
    concealment += 20;
  }

  // concealment cap is 50% normally
  concealment_cap = MIN(MAX_CONCEAL, concealment);

  /* vanish can push us over */
  if (char_has_mud_event(ch, eVANISH))
  {
    concealment_cap += 25;
    if (HAS_FEAT(ch, FEAT_IMPROVED_VANISH))
      concealment_cap += 75;
  }

  return bloodline_reduce_concealment(attacker, concealment_cap);
}

int ranged_concealment(struct char_data *ch, struct char_data *victim, int attack_type)
{
  int concealment = compute_concealment(victim, ch);
  if (concealment < 50 && ch && HAS_FEAT(ch, FEAT_IMPROVED_PRECISE_SHOT) &&
      (attack_type == ATTACK_TYPE_RANGED || attack_type == ATTACK_TYPE_PSIONICS ||
       attack_type == ATTACK_TYPE_ELDRITCH_BLAST))
    return 0;
  return concealment;
}

/* this function lets damage_handling know that the given attacktype
   is VALID for being handled, otherwise ignore this attack */
bool ok_damage_handling(int attacktype)
{
  switch (attacktype)
  {
  case TYPE_SUFFERING:
    return FALSE;
  case SKILL_BASH:
    return FALSE;
  case SKILL_TRIP:
    return FALSE;
  case SPELL_POISON:
    return FALSE;
  case SPELL_SPIKE_GROWTH:
    return FALSE;
  case SKILL_CHARGE:
    return FALSE;
  case SKILL_BODYSLAM:
    return FALSE;
  case SKILL_SPRINGLEAP:
    return FALSE;
  case SKILL_SHIELD_PUNCH:
    return FALSE;
  case SKILL_SHIELD_CHARGE:
    return FALSE;
  case SKILL_SHIELD_SLAM:
    return FALSE;
  case SKILL_DIRT_KICK:
    return FALSE;
  case SKILL_SAP:
    return FALSE;
  }
  return TRUE;
}

/* returns modified damage, process elements/resistance/avoidance
   -1 means we're gonna go ahead and exit damage()
   anything that goes through here will affect ALL damage, whether
   skill or spell, etc */
/* Native hit avoidance, shared by the ordinary damage path and the once-per-attack
 * Epic Dodge interception. No HP, DR, shields or on-hit effects are resolved here. */
static int native_weapon_avoidance(struct char_data *ch,struct char_data *victim,int attacktype,int dam_type,int attack_type)
{
  bool is_spell=is_spell_or_spell_like(attacktype);
  struct obj_data *weapon=is_using_ranged_weapon(ch,TRUE);
  int dam=1;
    if (!is_spell && AFF_FLAGGED(ch, AFF_BLINKING) && rand_number(1, 100) <= 20)
    {
      act("$n blinks out just as $e strikes, missing $N!", FALSE, ch, NULL, victim, TO_NOTVICT);
      act("You blink out just as you strike, missing $N!", FALSE, ch, NULL, victim, TO_CHAR);
      act("$n blinks out just as $e strikes, missing you!", FALSE, ch, NULL, victim, TO_VICT);
      return -1;
    }

    /* handle concealment */
    int concealment = ranged_concealment(ch, victim, attack_type);
    if (!is_spell && attacktype >= TYPE_HIT && attacktype < TYPE_HIT + NUM_ATTACK_TYPES &&
        concealment > 0 && class_revelation(ch, victim)) concealment = 0;
    /* seeking weapons (ranged weapons only) bypass concealment always */
    if (weapon && OBJ_FLAGGED(weapon, ITEM_SEEKING))
      concealment = 0;
    /* Pinpoint Accuracy (Ranger) - ignore concealment with ranged attacks */
    if (weapon && has_perk(ch, PERK_RANGER_PINPOINT_ACCURACY))
      concealment = 0;
    if (affected_by_spell(ch, PSIONIC_INEVITABLE_STRIKE))
      concealment = 0;
    if (dice(1, 100) <= concealment && !is_spell)
    {
      send_combat_roll_info(victim, "\tW<conceal:%d>\tn", concealment);
      send_combat_roll_info(ch, "\tR<oconceal:%d>\tn", concealment);
      return -1;
    }

    /* trelux racial dodge */
    if (GET_RACE(victim) == RACE_TRELUX && !rand_number(0, 4) && !is_spell)
    {
      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "\tWYou leap away avoiding the attack!\tn\r\n");
      }

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "\tRYou fail to cause %s any harm as he leaps away!\tn\r\n",
                     PERS(victim, ch));
      }

      act("$n fails to harm $N as $S leaps away!", ACT_CONDENSE_VALUE, ch, 0, victim, TO_NOTVICT);
      return -1;
    }

    /* stalwart defender */
    if (HAS_FEAT(victim, FEAT_LAST_WORD) && !rand_number(0, 9) && !is_spell)
    {
      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "\tWYour defensive stance holds firm against the onlsaught!\tn\r\n");
      }

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch,
                     "\tRYou fail to cause %s any harm as the defensive stance holds firms!\tn\r\n",
                     PERS(victim, ch));
      }

      act("$n fails to harm $N as the defensive stance holds firm!", ACT_CONDENSE_VALUE, ch, 0,
          victim, TO_NOTVICT);

      return -1;
    }

    /* epic shield user */
    if (GET_EQ(victim, WEAR_SHIELD) && dam_type != DAM_MENTAL &&
        (HAS_FEAT(victim, FEAT_EPIC_SHIELD_USER) * 10) >= rand_number(1, 100))
    {
      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "\tWYour %s holds firm against the onlsaught!\tn\r\n",
                     GET_OBJ_SHORT(GET_EQ(victim, WEAR_SHIELD)));
      }

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "\tR%s\tR blocks the attack with %s\tR!\tn\r\n", PERS(victim, ch),
                     GET_OBJ_SHORT(GET_EQ(victim, WEAR_SHIELD)));
      }

      act("$N blocks the attack from $n with $p!", ACT_CONDENSE_VALUE, ch,
          GET_EQ(victim, WEAR_SHIELD), victim, TO_NOTVICT);

      return -1;
    }

    /* mirror image gives (1 / (# of image + 1)) chance of hitting */
    /* Don't allow mirror image to absorb spells - Danavan 2018-04-09 */
    if (!is_spell &&
        (affected_by_spell(victim, SPELL_MIRROR_IMAGE) ||
         affected_by_spell(victim, SPELL_GREATER_MIRROR_IMAGE)) &&
        dam > 0)
    {
      if (GET_IMAGES(victim) > 0)
      {
        if (rand_number(0, GET_IMAGES(victim)))
        {
          if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
          {
          }
          else
          {
            send_to_char(victim, "\tWOne of your images is destroyed!\tn\r\n");
          }

          if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
          {
          }
          else
          {
            send_to_char(ch,
                         "\tRYou have struck an illusionary "
                         "image of %s!\tn\r\n",
                         PERS(victim, ch));
          }

          act("$n struck an illusionary image of $N!", ACT_CONDENSE_VALUE, ch, 0, victim,
              TO_NOTVICT);

          GET_IMAGES(victim)
          --;

          if (GET_IMAGES(victim) <= 0)
          {
            send_to_char(victim, "\t2All of your illusionary "
                                 "images are gone!\tn\r\n");
            affect_from_char(victim, SPELL_MIRROR_IMAGE);
            affect_from_char(victim, SPELL_GREATER_MIRROR_IMAGE);
          }
          return -1;
        }
      }
      else
      {
        // dummy check
        send_to_char(victim, "\t2All of your illusionary "
                             "images are gone!\tn\r\n");
        affect_from_char(victim, SPELL_MIRROR_IMAGE);
        affect_from_char(victim, SPELL_GREATER_MIRROR_IMAGE);
      }
    }

  return 0;
}

static bool epic_natural_avoidance(struct char_data *ch,struct char_data *vict,int wtype,int damtype,int attacktype)
{
  bool dodge;
  if(ch->epic_attack_depth || !epic_feat_rank(vict,FEAT_EPIC_DODGE)) return FALSE;
  if(native_weapon_avoidance(ch,vict,wtype,damtype,attacktype)<0) return TRUE;
  ch->epic_attack_depth=1;ch->epic_attack_critical=FALSE;
  dodge=epic_third_dodge(ch,vict,wtype,damtype);
  ch->epic_attack_depth=0;ch->epic_attack_dodged=FALSE;
  if(!dodge) ch->epic_prechecked_victim=GET_ID(vict);
  return dodge;
}

static int damage_handling_epic(struct char_data *ch, struct char_data *victim, int dam,
                                int attacktype, int dam_type, int attack_type, int epic_credit, unsigned int origin);
int damage_handling(struct char_data *ch, struct char_data *victim, int dam, int attacktype,
                    int dam_type, int attack_type)
{
  return damage_handling_epic(ch, victim, dam, attacktype, dam_type, attack_type, -1, LEG_ORIGIN_NORMAL);
}
static int damage_handling_epic(struct char_data *ch, struct char_data *victim, int dam,
                                int attacktype, int dam_type, int attack_type, int epic_credit, unsigned int origin)
{
  bool is_spell = FALSE;
  struct obj_data *weapon = NULL;
  weapon = is_using_ranged_weapon(ch, true);
  int damage_reduction = 0, dr_reduction = 0;
  float damtype_reduction = 0;

  if (ch && victim && ch!=victim && IS_NPC(ch) && ch->monster_sunlight_powerless &&
      IN_ROOM(ch)!=NOWHERE && IN_SUNLIGHT(ch)) return 0;
  /* lets figure out if this attacktype is magical or not */
  if (is_spell_or_spell_like(attacktype))
    is_spell = TRUE;

  /* checking for actual damage, acceptable attacktypes and other dummy checks */
  if (dam > 0 && ok_damage_handling(attacktype) && victim != ch)
  {
    if (dam_type==DAM_NEGATIVE && IS_NPC(victim) && victim->monster_negative_affinity) {
      GET_HIT(victim)=MIN(GET_MAX_HIT(victim),GET_HIT(victim)+dam);
      update_pos(victim); return 0;
    }
    if ((dam_type==DAM_FIRE && MON_HAS_IMM(victim,MON_IMM_FIRE)) ||
        (dam_type==DAM_COLD && MON_HAS_IMM(victim,MON_IMM_COLD)) ||
        (dam_type==DAM_ACID && MON_HAS_IMM(victim,MON_IMM_ACID)) ||
        (dam_type==DAM_ELECTRIC && MON_HAS_IMM(victim,MON_IMM_ELECTRIC)) ||
        (dam_type==DAM_SOUND && MON_HAS_IMM(victim,MON_IMM_SONIC)) ||
        (dam_type==DAM_POISON && MON_HAS_IMM(victim,MON_IMM_POISON))) return 0;
    if (dam_type == DAM_POISON && !can_poison(victim))
      return 0;
    if (IS_NPC(victim) && victim->monster_incorporeal && !IS_INCORPOREAL(ch) &&
        !is_using_ghost_touch_weapon(ch) && !AFF_FLAGGED(ch,AFF_BLINKING) &&
        dam_type!=DAM_FORCE && attacktype!=ABILITY_CHANNEL_POSITIVE_ENERGY &&
        attacktype!=ABILITY_CHANNEL_NEGATIVE_ENERGY)
    {
      struct obj_data *strike=NULL;
      if (attack_type==ATTACK_TYPE_OFFHAND || attack_type==ATTACK_TYPE_OFFHAND_SNEAK)
        strike=GET_EQ(ch,WEAR_WIELD_OFFHAND);
      else if (attack_type==ATTACK_TYPE_RANGED) strike=weapon;
      else if (attack_type==ATTACK_TYPE_PRIMARY || attack_type==ATTACK_TYPE_PRIMARY_SNEAK || attack_type==ATTACK_TYPE_TWOHAND)
        strike=GET_EQ(ch,WEAR_WIELD_2H) ? GET_EQ(ch,WEAR_WIELD_2H) : GET_EQ(ch,WEAR_WIELD_1);
      if (!is_spell && !(strike && IS_SET_AR(GET_OBJ_EXTRA(strike),ITEM_MAGIC)) &&
          !HAS_EVOLUTION(ch,EVOLUTION_MAGIC_ATTACKS) && !AFF2_FLAGGED(ch,AFF2_MAGIC_ATTACKS)) return 0;
      dam/=2;
    }

    if (!origin && !(ch->epic_attack_depth<=1 && ch->epic_prechecked_victim==GET_ID(victim)) &&
        native_weapon_avoidance(ch,victim,attacktype,dam_type,attack_type)<0) return -1;

    // we'll apply the cedit configuration for altered spell damage
    if (!origin && is_spell && !IS_NPC(ch) && GET_CASTING_CLASS(ch) != CLASS_UNDEFINED)
    {
      switch (GET_CASTING_CLASS(ch))
      {
      case CLASS_WIZARD:
      case CLASS_SORCERER:
      case CLASS_BARD:
        dam = dam * (100 + CONFIG_ARCANE_DAMAGE) / 100;
        break;

      case CLASS_CLERIC:
      case CLASS_DRUID:
      case CLASS_PALADIN:
      case CLASS_RANGER:
        dam = dam * (100 + CONFIG_DIVINE_DAMAGE) / 100;
        break;

      case CLASS_PSIONICIST:
        dam = dam * (100 + CONFIG_PSIONIC_DAMAGE) / 100;
        break;

      case CLASS_ALCHEMIST:
        // place holder in case we want to adjust alchemy damage down the line -- Gicker
        break;
      }
      // To ensure they don't get the bonus on subsequent spells/powers unless casting_class has been set again
      GET_CASTING_CLASS(ch) = CLASS_UNDEFINED;
    }

    else if (!origin && is_spell && IS_NPC(ch))
    {
      dam *= 0.75;
    }

    else if (!origin && !is_spell && victim &&
             ((IS_EVIL(victim) &&
               group_member_affected_by_spell(ch, SPELL_LITANY_OF_RIGHTEOUSNESS) &&
               has_aura_of_good(ch)) ||
              (IS_GOOD(victim) && group_member_affected_by_spell(ch, SPELL_LITANY_OF_DAMNATION) &&
               has_aura_of_evil(ch))))
    {
      dam *= 2;
      if (((IS_EVIL(victim) && has_aura_of_evil(victim)) ||
           (IS_GOOD(victim) && has_aura_of_good(victim))) &&
          !affected_by_spell(victim, SPELL_EFFECT_DAZZLED))
      {
        struct affected_type af = {0};
        new_affect(&af);
        af.spell = SPELL_EFFECT_DAZZLED;
        af.location = APPLY_SPECIAL;
        af.modifier = 0;
        af.duration = dice(1, 4);
        SET_BIT_AR(af.bitvector, AFF_DAZZLED);
        affect_to_char(victim, &af);
        act("You are dazzled by $n's attack.", false, ch, 0, victim, TO_VICT);
        act("$N is dazzled by Your attack.", false, ch, 0, victim, TO_CHAR);
        act("$N is dazzled by $n's attack.", false, ch, 0, victim, TO_NOTVICT);
      }
    }

    // some damage types cannot be reduced or resisted, such as a vampire's blood drain ability
    if (can_dam_be_resisted(dam_type))
    {
      /* energy absorption system */
      if (!origin) absorb_energy_conversion(victim, dam_type, dam);
      damage_reduction = compute_energy_absorb(victim, dam_type);
      dam -= compute_energy_absorb(victim, dam_type);
    }

    if (!IS_WEAPON(attacktype))
    {
      /* once Damage Reduction is ready to launch, this should be removed */
      dam = handle_warding(ch, victim, dam);
      /* Apply Damage Reduction */
      dam = apply_damage_reduction_typed_context(ch, victim, dam, attack_type, dam_type, !is_spell);
    }

    if (dam <= 0 && (ch != victim))
    {
      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "\tWYou absorb all the damage! (%d)\tn\r\n", damage_reduction);
      }

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "\tRYou fail to cause %s any harm! (energy absorb: %d)\tn\r\n",
                     PERS(victim, ch), damage_reduction);
      }

      act("$n fails to do any harm to $N!", ACT_CONDENSE_VALUE, ch, 0, victim, TO_NOTVICT);

      return -1;
    }
    else if (damage_reduction)
    {
      if (show_combat_roll(victim))
      {
        if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
        {
        }
        else
        {
          send_combat_roll_info(victim, "\tW<EA:%d>\tn", damage_reduction);
        }
      }

      if (show_combat_roll(ch))
      {
        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
        {
        }
        else
        {
          send_combat_roll_info(ch, "\tR<oEA:%d>\tn", damage_reduction);
        }
      }
    }

    /* damage type PERCENTAGE reduction */
    // some damage types cannot be reduced or resisted, such as a vampire's blood drain ability
    if (can_dam_be_resisted(dam_type))
    {
      damtype_reduction = (float)compute_damtype_reduction(victim, dam_type, ch, attacktype);
      damtype_reduction = (((float)(damtype_reduction / 100.0)) * (float)dam);
      dam -= (int)damtype_reduction;
    }

    if (dam <= 0 && (ch != victim))
    {
      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "\tWYou absorb all the damage! (%d)\tn\r\n", (int)damtype_reduction);
      }

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "\tRYou fail to cause %s any harm! (dam-type reduction: %d)\tn\r\n",
                     PERS(victim, ch), (int)damtype_reduction);
      }

      act("$n fails to do any harm to $N!", ACT_CONDENSE_VALUE, ch, 0, victim, TO_NOTVICT);

      return -1;
    }
    else if (damtype_reduction < 0)
    {
      /* no reduction, vulnerability */

      if (show_combat_roll(victim))
      {
        if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
        {
        }
        else
        {
          send_combat_roll_info(victim, "\tR<TR:%d>\tn", (int)damtype_reduction);
        }
      }

      if (show_combat_roll(ch))
      {
        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
        {
        }
        else
        {
          send_combat_roll_info(ch, "\tW<oTR:%d>\tn", (int)damtype_reduction);
        }
      }
    }
    else if (damtype_reduction > 0)
    {
      if (show_combat_roll(victim))
      {
        if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
        {
        }
        else
        {
          send_combat_roll_info(victim, "\tW<TR:%d>\tn", (int)damtype_reduction);
        }
      }

      if (show_combat_roll(ch))
      {
        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
        {
        }
        else
        {
          send_combat_roll_info(ch, "\tR<oTR:%d>\tn", (int)damtype_reduction);
        }
      }
    }

    /* damage reduction system (old version) */
    if (!is_spell)
    {
      // We want to handle incorporeal affect on damage before applying damage reduction
      // damage by a spell will always do full damage to incorporeal creatures
      // we halve damage against an incorporeal person in most circumstances
      if (IS_INCORPOREAL(victim) && !(IS_NPC(victim) && victim->monster_incorporeal))
      {
        // damage is normal if you're using a ghost touch weapon, or you're incorporeal yourself
        if (is_using_ghost_touch_weapon(ch) || IS_INCORPOREAL(ch) || AFF_FLAGGED(ch, AFF_BLINKING))
          ;
        else
          dam /= 2;
      }
      // The same is also true.  If you are incorporeal and your foe isn't, you deal 1/2 damage
      // If you're using a ghost touch weapon you do full damage
      else if (IS_INCORPOREAL(ch))
      {
        // damage is normal if you're using a ghost touch weapon, or if your foe is also incorporeal
        if (is_using_ghost_touch_weapon(victim) || IS_INCORPOREAL(victim))
          ;
        else
          dam /= 2;
      }

      damage_reduction = compute_damage_reduction(victim, dam_type);

      /* Blackguard: Defiant Hide adds DR against holy damage or good foes */
      if (!IS_NPC(victim) && has_blackguard_defiant_hide(victim))
      {
        int defiant_dr = 0;
        if (ch && IS_GOOD(ch))
          defiant_dr += 2;
        if (dam_type == DAM_HOLY)
          defiant_dr += 2;
        damage_reduction += defiant_dr;
      }

      if (affected_by_spell(victim, ABILITY_AFFECT_STONES_ENDURANCE))
      {
        damage_reduction += dice(1, 12) + GET_CON_BONUS(victim);
        act("The rocky hardness of your skin deflects some of the damage, then crumbles to dust.",
            FALSE, victim, 0, 0, TO_CHAR);
        act("The rocky hardness of $n's skin deflects some of the damage, then crumbles to dust.",
            FALSE, victim, 0, 0, TO_ROOM);
        affect_from_char(victim, ABILITY_AFFECT_STONES_ENDURANCE);
      }

      dr_reduction += MAX(0, HAS_EVOLUTION(ch, EVOLUTION_DAMAGE_REDUCTION) * 3);

      /* Ranger Deadly Aim - DR penetration for ranged attacks */
      if (!IS_NPC(ch) && weapon != NULL)
      {
        int ranger_dr_pen = get_ranger_dr_penetration(ch);
        if (ranger_dr_pen > 0)
        {
          dr_reduction += ranger_dr_pen;
        }
      }

      /* Inquisitor Prey's Weakness: ignore half of target DR vs studied target */
      if (!IS_NPC(ch) && has_inquisitor_preys_weakness(ch) &&
          is_inquisitor_studied_target(ch, victim))
      {
        int ignored_dr = get_inquisitor_preys_weakness_dr_reduction(ch, damage_reduction);
        dr_reduction += ignored_dr;
      }

      if (!is_spell && epic_credit >= 0)
        dr_reduction = MAX(dr_reduction, MAX(0, epic_rage_penetration(ch, attack_type) - epic_credit));
      damage_reduction -= dr_reduction;

      damage_reduction = MAX(0, damage_reduction);

      dam -= MIN(dam, damage_reduction);

      if (!dam && (ch != victim))
      {
        if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(victim, "\tWYou absorb all the damage! (%d)\tn\r\n", damage_reduction);
        }

        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(ch, "\tRYou fail to cause %s any harm! (damaged reduction: %d)\tn\r\n",
                       PERS(victim, ch), damage_reduction);
        }

        act("$n fails to do any harm to $N!", ACT_CONDENSE_VALUE, ch, 0, victim, TO_NOTVICT);

        return -1;
      }
      else if (damage_reduction)
      {
        if (show_combat_roll(victim))
        {
          if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
          {
          }
          else
          {
            send_combat_roll_info(victim, "\tW<DR:%d>\tn", damage_reduction);
          }
        }

        if (show_combat_roll(ch))
        {
          if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
          {
          }
          else
          {
            send_combat_roll_info(ch, "\tR<oDR:%d>\tn", damage_reduction);
          }
        }
      }
    }

    /* inertial barrier - damage absorption using psp */
    if (AFF_FLAGGED(victim, AFF_INERTIAL_BARRIER) && dam && !rand_number(0, 1) &&
        can_dam_be_resisted(dam_type))
    {
      send_to_char(ch, "\twYour attack is absorbed by some manner of invisible barrier.\tn\r\n");
      GET_PSP(victim) -= (1 + (dam / 5));
      if (GET_PSP(victim) <= 0)
      {
        // affect_from_char(victim, SPELL_INERTIAL_BARRIER);
        REMOVE_BIT_AR(AFF_FLAGS(victim), AFF_INERTIAL_BARRIER);
        send_to_char(victim, "Your mind can not maintain the barrier anymore.\r\n");
      }
      dam = 0;
    }

  } /* end big dummy check if() */

  return dam;
}

/* Split only coins actually picked up from the corpse. */
static void autosplit_corpse_coins(struct char_data *looter)
{
  long long before = GET_GOLD(looter), gained;
  char amount[MEDIUM_STRING];
  do_get(looter, "all.coin corpse", 0, 0);
  gained = (long long)GET_GOLD(looter) - before;
  if (gained <= 0) return;
  snprintf(amount, sizeof(amount), "%d", (int)MIN(gained, INT_MAX));
  do_split(looter, amount, 0, 0);
}

/* victim died at the hands of ch
 * this is called before die() to handle xp gain, corpse, memory and
 * a handful of other things */
int dam_killed_vict(struct char_data *ch, struct char_data *victim)
{
  long local_gold = 0, happy_gold = 0;
  struct char_data *tmp_char = NULL, *tch = NULL;
  struct obj_data *corpse_obj;
  bool stored_pet_death = is_revivable_pet(victim);

  if (IS_NPC(victim) && victim->char_specials.oracle_bones_owner)
  {
    if (FIGHTING(ch) == victim) stop_fighting(ch);
    if (FIGHTING(victim)) stop_fighting(victim);
    GET_POS(victim) = POS_DEAD;
    extract_char(victim);
    return -1;
  }

  if (!ok_damage_shopkeeper(ch, victim) || MOB_FLAGGED(victim, MOB_NOKILL) ||
      !is_mission_mob(ch, victim))
  {
    send_to_char(ch, "This mob is immune to your attack.\r\n");
    if (FIGHTING(ch) && FIGHTING(ch) == victim)
      stop_fighting(ch);
    if (FIGHTING(victim) && FIGHTING(victim) == ch)
      stop_fighting(victim);
    return (0);
  }

  // checking to see if they've been having their blood drained by a vampire
  // so we know if the corpse can be used to create vampire spawn
  if (IS_NPC(victim) && IS_HUMANOID(victim) && IN_ROOM(victim) != NOWHERE && IN_ROOM(ch) != NOWHERE)
  {
    for (tch = world[IN_ROOM(victim)].people; tch; tch = tch->next_in_room)
    {
      if (FIGHTING(tch) == victim && IS_VAMPIRE(tch) && tch != victim &&
          affected_by_spell(tch, ABILITY_BLOOD_DRAIN))
        victim->char_specials.drainKilled = TRUE;
    }
  }

  epic_destiny_prepare_death(victim,ch);
  clan_source_death(victim, ch);
  epic_destiny_source_death(victim, ch);
  legendary_boss_death(victim, ch);
  GET_POS(victim) = POS_DEAD;

  if (ch != victim && (IS_NPC(victim) || victim->desc))
  { // xp gain
    /* pets give xp to their master */
    if (IS_PET(ch) && ch->master && IN_ROOM(ch) == IN_ROOM(ch->master))
    {
      if (GROUP(ch->master))
        group_gain(ch->master, victim);
      else
        solo_gain(ch->master, victim);
    }
    else if (IS_NPC(ch) && ch->confuser_idnum > 0 && is_pc_idnum_in_room(ch, ch->confuser_idnum))
    {
      if (GROUP(ch))
        group_gain(ch, victim);
      else
        solo_gain(ch, victim);
    }
    else
    {
      if (GROUP(ch))
        group_gain(ch, victim);
      else
        solo_gain(ch, victim);
    }

    /* Inquisitor Judgment Recovery: Restore one judgment use when reducing enemy to 0 HP */
    if (!IS_NPC(ch) && CLASS_LEVEL(ch, CLASS_INQUISITOR) > 0 &&
        has_inquisitor_judgment_recovery(ch))
    {
      if (!char_has_mud_event(ch, eJUDGMENT_RECOVERY_USED))
      {
        struct mud_event_data *pMudEvent = NULL;
        int uses = 0;
        char buf[MAX_STRING_LENGTH];

        /* Try to restore one daily use of judgement */
        pMudEvent = char_has_mud_event(ch, eJUDGEMENT);
        if (pMudEvent && pMudEvent->sVariables)
        {
          if (sscanf(pMudEvent->sVariables, "uses:%d", &uses) == 1 && uses > 0)
          {
            uses--;
            free(pMudEvent->sVariables);
            snprintf(buf, sizeof(buf), "uses:%d", uses);
            pMudEvent->sVariables = strdup(buf);

            send_to_char(ch, "Your divine connection surges! You recover a judgment use.\r\n");
            act("$n's eyes flash with renewed divine authority.", FALSE, ch, 0, 0, TO_ROOM);
          }
        }

        /* Mark as used this encounter */
        attach_mud_event(new_mud_event(eJUDGMENT_RECOVERY_USED, ch, NULL), 0);
      }
    }
  }

  resetCastingData(victim); // stop casting
  CLOUDKILL(victim) = 0;    // stop any cloudkill bursts
  DOOM(victim) = 0;         // stop any creeping doom
  TENACIOUS_PLAGUE(victim) = 0;
  INCENDIARY(victim) = 0; // stop any incendiary bursts

  // Stop the killer's blood drain
  if (affected_by_spell(ch, ABILITY_BLOOD_DRAIN))
  {
    affect_from_char(ch, ABILITY_BLOOD_DRAIN);
    send_to_char(ch, "You finish feeding on the blood of your opponent and must seek a new target "
                     "to continue feeding.\r\n");
  }

  if (!IS_NPC(victim))
  { // forget victim, log
    mudlog(BRF, LVL_IMMORT, TRUE, "%s killed by %s (%d) at %s (%d)", GET_NAME(victim), GET_NAME(ch),
           GET_MOB_VNUM(ch), world[IN_ROOM(victim)].name, GET_ROOM_VNUM(IN_ROOM(victim)));
    if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_MEMORY))
      forget(ch, victim);
    if (IS_NPC(ch) && HUNTING(ch) == victim)
      HUNTING(ch) = NULL;
  }

  if (IN_ARENA(ch) || IN_ARENA(victim))
  {
    struct descriptor_data *pt = NULL;

    for (pt = descriptor_list; pt; pt = pt->next)
    {
      if (IS_PLAYING(pt) && pt->character)
      {
        if (GROUP(ch) && GROUP(ch)->members->iSize)
        {
          send_to_char(pt->character,
                       "\tR[\tW%s\tR]\tn %s of %s's group has defeated %s in the Arena!\r\n",
                       MOB_FLAGGED(ch, MOB_HUNTS_TARGET) ? "Hunt" : "Info", GET_NAME(ch),
                       GET_NAME(ch->group->leader), GET_NAME(victim));
        }
        else if (IS_NPC(ch) && ch->master)
        {
          send_to_char(pt->character,
                       "\tR[\tW%s\tR]\tn %s's follower has defeated %s in the Arena!\r\n",
                       MOB_FLAGGED(ch, MOB_HUNTS_TARGET) ? "Hunt" : "Info", GET_NAME(ch->master),
                       GET_NAME(victim));
        }
        else
        {
          send_to_char(pt->character, "\tR[\tW%s\tR]\tn %s has defeated %s in the Arena!\r\n",
                       MOB_FLAGGED(ch, MOB_HUNTS_TARGET) ? "Hunt" : "Info", GET_NAME(ch),
                       GET_NAME(victim));
        }
      }
    }
  }

  if (IS_NPC(victim) && !stored_pet_death)
  { // determine gold before corpse created
    if ((IS_HAPPYHOUR) && (IS_HAPPYGOLD))
    {
      happy_gold = (long)(GET_GOLD(victim) * (((float)(HAPPY_GOLD)) / (float)100));
      happy_gold = MAX(0, happy_gold);
      increase_gold(victim, happy_gold);
    }
    {
      struct char_data *reward_owner = IS_NPC(ch) && ch->master ? ch->master : ch;
      long rewarded_gold =
          apply_account_reward_bonus(reward_owner, GET_GOLD(victim), ACCOUNT_BONUS_GOLD);
      increase_gold(victim, rewarded_gold - GET_GOLD(victim));
    }
    local_gold = GET_GOLD(victim);
  }

  /* corpse should be made here */
  die(victim, ch);

  /* todo: maybe make die() return a value to let us know if there really is a corpse */

  if (!stored_pet_death)
  {
    // handle dead mob and PRF_

    /* auto split / auto gold */
    if (!IS_NPC(ch) && GROUP(ch) && (local_gold > 0) && PRF_FLAGGED(ch, PRF_AUTOSPLIT))
    {
      generic_find("corpse", FIND_OBJ_ROOM, ch, &tmp_char, &corpse_obj);
      if (corpse_obj)
      {
        autosplit_corpse_coins(ch);
      }
    }
    else if (IS_NPC(ch) && GROUP(ch) && (local_gold > 0) && ch->master)
    {
      generic_find("corpse", FIND_OBJ_ROOM, ch->master, &tmp_char, &corpse_obj);
      if (corpse_obj)
      {
        if (!IS_NPC(ch->master) && PRF_FLAGGED(ch->master, PRF_AUTOSPLIT))
        {
          autosplit_corpse_coins(ch->master);
        }
        else if (IS_NPC(ch->master) && ch->master->master &&
                 (IN_ROOM(ch->master) == IN_ROOM(ch->master->master)) &&
                 !IS_NPC(ch->master->master) && PRF_FLAGGED(ch->master->master, PRF_AUTOSPLIT))
        {
          autosplit_corpse_coins(ch->master->master);
        }
      }
    }
    else if (!IS_NPC(ch) && (ch != victim) && PRF_FLAGGED(ch, PRF_AUTOGOLD))
    {
      do_get(ch, "all.coin corpse", 0, 0);
      do_get(ch, "all.coin", 0, 0); // added for incorporeal - no corpse -zusuk
    }
    else if (IS_NPC(ch) && ch->master && (ch != victim) && (ch->master != victim))
    {
      if (!IS_NPC(ch->master) && PRF_FLAGGED(ch->master, PRF_AUTOGOLD))
      {
        do_get(ch->master, "all.coin corpse", 0, 0);
        do_get(ch->master, "all.coin", 0, 0); // added for incorporeal - no corpse -zusuk
      }
      else if (IS_NPC(ch->master) && ch->master->master &&
               (IN_ROOM(ch->master) == IN_ROOM(ch->master->master)) &&
               !IS_NPC(ch->master->master) && PRF_FLAGGED(ch->master->master, PRF_AUTOGOLD))
      {
        do_get(ch->master->master, "all.coin corpse", 0, 0);
        do_get(ch->master->master, "all.coin", 0, 0); // added for incorporeal - no corpse -zusuk
      }
    }

    struct group_data *group = GROUP(ch);

    /* autoloot */
    if (group && IS_SET(GROUP_FLAGS(group), GROUP_LOOTZ))
    {
      /* only the leader will be looting */

      if (GROUP_LEADER(group) == ch)
        do_get(ch, "all corpse", 0, GET_SUBCMD_GLOOT);
    }
    else
    {
      if (!IS_NPC(ch) && (ch != victim) && PRF_FLAGGED(ch, PRF_AUTOLOOT))
      {
        do_get(ch, "all corpse", 0, 0);
        // do_get(ch, "all.coin", 0, 0);  //added for incorporeal - no corpse
      }
      else if (IS_NPC(ch) && (ch != victim) && ch->master && (IN_ROOM(ch) == IN_ROOM(ch->master)))
      {
        if (!IS_NPC(ch->master) && PRF_FLAGGED(ch->master, PRF_AUTOLOOT))
          do_get(ch->master, "all corpse", 0, 0);
        else if (IS_NPC(ch->master) && ch->master->master &&
                 (IN_ROOM(ch->master) == IN_ROOM(ch->master->master)) &&
                 !IS_NPC(ch->master->master) && PRF_FLAGGED(ch->master->master, PRF_AUTOLOOT))
          do_get(ch->master->master, "all corpse", 0, 0);
      }
    }

    /* autosac */
    if (IS_NPC(victim) && !IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTOSAC))
    {
      do_sac(ch, "corpse", 0, 0);
    }
    else if (IS_NPC(ch) && (ch != victim) && ch->master && (IN_ROOM(ch) == IN_ROOM(ch->master)))
    {
      if (!IS_NPC(ch->master) && PRF_FLAGGED(ch->master, PRF_AUTOSAC))
        do_sac(ch->master, "corpse", 0, 0);
      else if (IS_NPC(ch->master) && ch->master->master &&
               (IN_ROOM(ch->master) == IN_ROOM(ch->master->master)) &&
               !IS_NPC(ch->master->master) && PRF_FLAGGED(ch->master->master, PRF_AUTOSAC))
        do_sac(ch->master, "corpse", 0, 0);
    }
  }

  for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
  {
    if (tch->char_specials.post_combat_messages)
    {
      int post_gold = tch->char_specials.post_combat_gold;
      int post_exp = tch->char_specials.post_combat_exp;
      int post_accexp = tch->char_specials.post_combat_account_exp;
      send_to_char(tch, "\tnYou receive");
      if (post_exp > 0)
        send_to_char(tch, " \tY%d EXP", post_exp);
      if (post_gold > 0)
        send_to_char(tch, " \tC%d GOLD", post_gold);
      if (post_accexp > 0)
        send_to_char(tch, " \tG%d ACCOUNT EXP", post_accexp);
      if (post_exp == 0 && post_gold == 0 && post_accexp == 0)
        send_to_char(tch, "\tn Nothing");
      send_to_char(tch, "\tn.\r\n");
    }
    tch->char_specials.post_combat_messages = false;
    tch->char_specials.post_combat_exp = tch->char_specials.post_combat_gold =
        tch->char_specials.post_combat_account_exp = 0;
  }


  /* all done! */
  return (-1);
}

// death < 0, no dam = 0, damage done > 0
/* ALLLLLL damage goes through this function */
/* probably need to bring in another variable letting us know our source, like:
   -melee attack
   -spell
   -item
   -etc */
/* if it's a spell, the spellnum will be carried through the w_type variable */
int damage(struct char_data *ch, struct char_data *victim, int dam, int w_type, int dam_type,
           int offhand)
{
  int result = damage_with_origin(ch, victim, dam, w_type, dam_type, offhand, LEG_ORIGIN_NORMAL);
  /* These attack commands make their own attack roll and bypass hit(). Do not
   * treat spell, proc, or periodic damage packets as additional attacks. */
  if (result > 0 && ch && victim &&
      (w_type == SKILL_HEADBUTT || w_type == SKILL_SPRINGLEAP || w_type == SKILL_BITE ||
       w_type == SKILL_SLAM || w_type == SKILL_SAP || w_type == SKILL_SHIELD_PUNCH ||
       w_type == SKILL_SHIELD_CHARGE || w_type == SKILL_SHIELD_SLAM))
  {
    bool unarmed = w_type == SKILL_HEADBUTT || w_type == SKILL_SPRINGLEAP ||
                   w_type == SKILL_BITE || w_type == SKILL_SLAM;
    if (monster_weapon_hit_riders(ch, victim, ATTACK_TYPE_PRIMARY, unarmed, FALSE) != 0) return -1;
  }
  return result;
}

int oracle_battle_morale(struct char_data *ch)
{
  int bonus = 0;
  if (!ch) return 0;
  if (ch->char_specials.oracle_battlecry_until > time(NULL))
    bonus = ch->char_specials.oracle_battlecry_bonus;
  if (!IS_NPC(ch) && ch->player_specials && AWAKE(ch) &&
      ch->player_specials->saved.oracle_mystery == ORACLE_BATTLE &&
      CLASS_LEVEL(ch, CLASS_ORACLE) >= 20)
    bonus = MAX(bonus, 2);
  return bonus;
}

int oracle_resiliency_remaining(struct char_data *ch)
{
  if (!ch || ch->char_specials.oracle_resiliency_until <= time(NULL)) return 0;
  return MAX(0, ch->char_specials.oracle_resiliency_hp);
}

struct oracle_flame_burn {
  long source_id, target_id;
  time_t expires;
  int dc, dice_count;
  struct oracle_flame_burn *next;
};
static struct oracle_flame_burn *oracle_flame_burns;

void oracle_flame_burning_purge(void)
{
  struct oracle_flame_burn **p = &oracle_flame_burns, *burn;
  while ((burn = *p))
  {
    if (burn->expires <= time(NULL) || !find_char(burn->source_id) || !find_char(burn->target_id))
    { *p = burn->next; free(burn); }
    else p = &burn->next;
  }
}

void oracle_flame_burning_hit(struct char_data *source, struct char_data *target, int damage_done)
{
  struct oracle_flame_burn *burn;
  time_t now = time(NULL);
  int count = 0;
  if (!source || !target || source == target || damage_done <= 0 || GET_HIT(target) <= 0 ||
      !ORACLE_HAS_FLAME_REVELATION(source, ORACLE_FLAME_BURNING_MAGIC) ||
      source->char_specials.oracle_flame_burning_disabled ||
      source->char_specials.oracle_flame_burning_ready > now ||
      source->epic_spell_depth != 1 || source->epic_cast_context != CAST_SPELL ||
      GET_CASTING_CLASS(source) != CLASS_ORACLE || !oracle_flame_fire_spell(source->epic_spell_context)) return;
  oracle_flame_burning_purge();
  for (burn = oracle_flame_burns; burn; burn = burn->next)
  {
    count++;
    if (burn->source_id == GET_ID(source) && burn->target_id == GET_ID(target)) break;
  }
  if (!burn)
  {
    if (count >= 256) return;
    CREATE(burn, struct oracle_flame_burn, 1);
    burn->source_id = GET_ID(source); burn->target_id = GET_ID(target);
    burn->next = oracle_flame_burns; oracle_flame_burns = burn;
  }
  burn->dc = 10 + CLASS_LEVEL(source, CLASS_ORACLE) / 2 + GET_CHA_BONUS(source);
  burn->dice_count = CLASS_LEVEL(source, CLASS_ORACLE) >= 11 ? 2 : 1;
  burn->expires = now + 30;
  source->char_specials.oracle_flame_burning_ready = now + (PULSE_VIOLENCE / PASSES_PER_SEC);
}

void oracle_flame_burning_turn(struct char_data *target)
{
  struct oracle_flame_burn **p = &oracle_flame_burns, *burn;
  long target_id = GET_ID(target);
  oracle_flame_burning_purge();
  while ((burn = *p))
  {
    struct char_data *source;
    int dc, dice_count;
    if (burn->target_id != target_id) { p = &burn->next; continue; }
    source = find_char(burn->source_id); dc = burn->dc; dice_count = burn->dice_count;
    *p = burn->next; free(burn); /* Remove before damage can re-enter combat. */
    if (!source || !target || IN_ROOM(source) == NOWHERE || IN_ROOM(source) != IN_ROOM(target) ||
        GET_HIT(source) <= 0 || GET_HIT(target) <= 0 || ROOM_FLAGGED(IN_ROOM(source), ROOM_PEACEFUL) ||
        !ORACLE_HAS_FLAME_REVELATION(source, ORACLE_FLAME_BURNING_MAGIC) ||
        !aoeOK(source, target, SPELL_FIRE_BOLT)) continue;
    if (!savingthrow_flatdc(source, target, SAVING_REFL, 0, dc, CAST_INNATE, EVOCATION, SPELL_FIRE_BOLT))
    {
      damage(source, target, dice(dice_count, 6), TYPE_UNDEFINED, DAM_FIRE, FALSE);
      if (find_char(target_id) != target || DEAD(target) ||
          (IS_NPC(target) && MOB_FLAGGED(target, MOB_NOTDEADYET)) ||
          (!IS_NPC(target) && PLR_FLAGGED(target, PLR_NOTDEADYET))) return;
    }
  }
}

int legendary_combat_packet(struct char_data *ch, struct char_data *victim, int dam, int w_type,
                            int dam_type, unsigned int origin, struct legendary_attack *technique,
                            int *extra)
{
  int legendary_bonus = 0;
  dam = legendary_effects_damage(
      ch, victim, dam, dam_type,
      IS_DRAGON(ch) && (w_type == SPELL_FIRE_BREATHE || w_type == SPELL_FROST_BREATHE ||
                        w_type == SPELL_LIGHTNING_BREATHE || w_type == SPELL_ACID_BREATHE ||
                        w_type == SPELL_POISON_BREATHE || w_type == SPELL_GAS_BREATHE ||
                        w_type == SPELL_DRACONIC_BLOODLINE_BREATHWEAPON ||
                        w_type == SPELL_DRAGONBORN_ANCESTRY_BREATH),
      origin);
  if (!origin && technique)
    legendary_bonus = legendary_technique_damage(ch, victim, dam, dam_type, technique);
  dam += legendary_bonus;
  if (!origin)
    legendary_record_action(ch, victim, LEG_ACTION_DAMAGE, NULL, MIN(dam, MAX(0, GET_HIT(victim))));
  if (victim->char_specials.monster_drain_temp_expiry <= time(NULL))
    victim->char_specials.monster_drain_temp_hp=0;
  if (victim->char_specials.monster_drain_temp_hp > 0 &&
      victim->char_specials.monster_drain_temp_hp >= MAX(oracle_resiliency_remaining(victim),
        MAX(epic_temporary_remaining(victim), MAX(legendary_temporary_remaining(victim),
          victim->char_specials.oracle_spirit_until > time(NULL) ? victim->char_specials.oracle_spirit_hp : 0))))
  {
    int absorbed=MIN(dam,victim->char_specials.monster_drain_temp_hp);
    victim->char_specials.monster_drain_temp_hp-=absorbed;
    dam-=absorbed;
  }
  else if (victim->char_specials.oracle_spirit_until > time(NULL) &&
      victim->char_specials.oracle_spirit_hp > MAX(oracle_resiliency_remaining(victim),
      MAX(epic_temporary_remaining(victim), legendary_temporary_remaining(victim))))
  {
    int absorbed = MIN(dam, victim->char_specials.oracle_spirit_hp);
    victim->char_specials.oracle_spirit_hp -= absorbed;
    dam -= absorbed;
  }
  else if (oracle_resiliency_remaining(victim) >
      MAX(epic_temporary_remaining(victim), legendary_temporary_remaining(victim)))
  {
    int absorbed = MIN(dam, oracle_resiliency_remaining(victim));
    victim->char_specials.oracle_resiliency_hp -= absorbed;
    dam -= absorbed;
  }
  else if (epic_temporary_remaining(victim)>legendary_temporary_remaining(victim))
    dam=epic_temporary_absorb(victim,dam);
  else
    dam = legendary_temporary_absorb(victim, dam);
  dam=epic_destiny_temporary_absorb(victim,dam);
  if (extra)
    *extra = legendary_bonus;
  return dam;
}

static bool combat_defensive_roll(struct char_data *ch, struct char_data *victim, int dam, int dam_type)
{
  /* defensive roll, avoids a lethal blow once every X minutes
   * X = about 7 minutes with current settings
   */
  if (!IS_NPC(victim) && ((GET_HIT(victim) - dam) <= 0) && HAS_FEAT(victim, FEAT_DEFENSIVE_ROLL) &&
      !char_has_mud_event(victim, eD_ROLL) && ch != victim && can_dam_be_resisted(dam_type))
  {
    act("\tWYou time a defensive roll perfectly and avoid the attack from"
        " \tn$N\tW!\tn",
        FALSE, victim, NULL, ch, TO_CHAR);
    act("$n \tRtimes a defensive roll perfectly and avoids your attack!\tn", FALSE, victim, NULL,
        ch, TO_VICT | TO_SLEEP);
    act("$n times a \tWdefensive roll\tn perfectly and avoids an attack "
        "from $N!\tn",
        FALSE, victim, NULL, ch, TO_NOTVICT);
    attach_mud_event(new_mud_event(eD_ROLL, victim, NULL), (2 * SECS_PER_MUD_DAY));
    return true;
  }

  return false;
}

static bool combat_legacy_lich_rejuvenation(struct char_data *ch, struct char_data *victim, int dam)
{
  /* lich rejuvenation, avoids and heals from a lethal blow once every X minutes
   * X = about 7 minutes with current settings - one game day
   */
  if (!IS_NPC(victim) && ((GET_HIT(victim) - dam) <= 0) && HAS_FEAT(victim, FEAT_LICH_REJUV) && !epic_destiny_undead_level(victim,DESTINY_LICH) &&
      !char_has_mud_event(victim, eLICH_REJUV) && ch != victim)
  {
    act("\tWYour phylactery explodes with power protecting you from the deadly attack from"
        " \tn$N\tW!\tn",
        FALSE, victim, NULL, ch, TO_CHAR);
    act("$n \tRcrumbles then quickly revives from the power of a phylactery as a result of your "
        "deadly attack!\tn",
        FALSE, victim, NULL, ch, TO_VICT | TO_SLEEP);
    act("$n crumbles in death but suddenly \tWflares with power from a phylactery\tn reviving in "
        "defiance of the deadly attack "
        "from $N!\tn",
        FALSE, victim, NULL, ch, TO_NOTVICT);

    attach_mud_event(new_mud_event(eLICH_REJUV, victim, NULL), (2 * SECS_PER_MUD_DAY));

    GET_HIT(victim) = GET_MAX_HIT(victim);
    GET_MOVE(victim) = GET_MAX_MOVE(victim);

    return true;
  }

  return false;
}

static bool combat_divine_sacrifice(struct char_data *ch, struct char_data *victim, int dam)
{
  /* Paladin Sacred Defender perk: Divine Sacrifice - take damage for ally */
  if (!IS_NPC(victim) && GROUP(victim) && (GET_HIT(victim) - dam) <= 0)
  {
    struct group_data *group = GROUP(victim);
    struct char_data *k = NULL;
    struct iterator_data it;

    /* Check if any grouped paladin can sacrifice for this victim */
    for (k = (struct char_data *)merge_iterator(&it, group->members); k != NULL;
         k = (struct char_data *)next_in_list(&it))
    {
      if (!IS_NPC(k) && k != victim && IN_ROOM(k) == IN_ROOM(victim) &&
          has_paladin_divine_sacrifice(k) && !char_has_mud_event(k, eDIVINE_SACRIFICE))
      {
        /* Paladin takes the damage instead */
        send_to_char(k, "\tWYou invoke Divine Sacrifice, taking the damage meant for %s!\tn\r\n",
                     PERS(victim, k));
        send_to_char(victim,
                     "\tW%s invokes Divine Sacrifice, taking the damage meant for you!\tn\r\n",
                     PERS(k, victim));
        act("\tW$n glows with divine light, taking the damage meant for $N!\tn", FALSE, k, 0,
            victim, TO_NOTVICT);

        /* Transfer damage to paladin */
        clan_source_action(k, ch, CLAN_COMBAT_MITIGATE, victim, dam);
        legendary_record_action(k, ch, LEG_ACTION_INTERCEPT, victim, dam);
        GET_HIT(k) -= dam;
        update_pos(k);

        /* Start 10 minute cooldown */
        attach_mud_event(new_mud_event(eDIVINE_SACRIFICE, k, NULL), 10 * 60 * PASSES_PER_SEC);

        /* Victim takes no damage */
        return true;
      }
    }
  }

  return false;
}

static void combat_late_survival(struct char_data *ch, struct char_data *victim, bool *survived)
{
  /* Blackguard: Undying Vigor - survive killing blow once per day */
  if (GET_HIT(victim) <= 0 && !IS_NPC(victim))
  {
    if (has_artificer_soulbound_infusion(victim) &&
        victim->player_specials->saved.soulbound_infusion_cooldown <= time(0))
    {
      int invention_idx = -1;
      int support_idx = -1;
      int inv_i = 0;
      char invention_name[MAX_INVENTION_SHORTDESC] = {'\0'};

      for (inv_i = 0; inv_i < victim->player_specials->saved.num_inventions; inv_i++)
      {
        struct player_invention *inv = &victim->player_specials->saved.inventions[inv_i];
        int spell_i = 0;
        bool support_device = TRUE;

        if (inv->broken)
          continue;

        if (invention_idx < 0)
          invention_idx = inv_i;

        for (spell_i = 0; spell_i < inv->num_spells; spell_i++)
        {
          int spellnum = inv->spell_effects[spell_i];

          if (spellnum <= 0 || spellnum >= NUM_SPELLS || spell_info[spellnum].violent)
          {
            support_device = FALSE;
            break;
          }
        }

        if (support_device)
        {
          support_idx = inv_i;
          break;
        }
      }

      if (support_idx >= 0)
        invention_idx = support_idx;

      if (invention_idx >= 0)
      {
        snprintf(invention_name, sizeof(invention_name), "%s",
                 victim->player_specials->saved.inventions[invention_idx].short_description);

        for (inv_i = invention_idx; inv_i < victim->player_specials->saved.num_inventions - 1;
             inv_i++)
        {
          victim->player_specials->saved.inventions[inv_i] =
              victim->player_specials->saved.inventions[inv_i + 1];
        }
        memset(&victim->player_specials->saved
                    .inventions[victim->player_specials->saved.num_inventions - 1],
               0, sizeof(struct player_invention));
        victim->player_specials->saved.num_inventions--;
        victim->player_specials->saved.soulbound_infusion_cooldown = time(0) + (15 * 60);
        GET_HIT(victim) = 1;
        if (survived) *survived = true;
        update_pos(victim);

        send_to_char(victim, "One of your bound infusions burns out as Soulbound Infusion keeps "
                             "you standing at 1 HP.\r\n");
        if (*invention_name)
          send_to_char(victim, "%s is consumed in the process.\r\n", invention_name);
        if (ch && ch != victim)
        {
          send_to_char(
              ch,
              "%s refuses to fall as a soulbound infusion detonates into a defensive surge!\r\n",
              PERS(victim, ch));
        }
        act("$n staggers but refuses to fall as a bound invention burns away in a flash of "
            "protective energy.",
            FALSE, victim, 0, 0, TO_ROOM);
      }
    }

    if (GET_HIT(victim) <= 0 && trigger_blackguard_undying_vigor(victim))
    {
      if (survived) *survived = true;
      /* Undying Vigor triggered, victim survives with 1 HP */
      /* Continue processing normally */
    }
  }

}

/* Instant-kill attacks normally bypass damage(). Give an eligible Death Knight
 * the same ordered survival checks without turning the execution into ordinary
 * damage subject to caps and resistance. Only audited hostile callers use this. */
bool combat_death_knight_survive_execution(struct char_data *ch, struct char_data *victim, int dam_type)
{
  int old_hp, old_pos, lethal;
  bool saved = false;
  if (!ch || !victim || ch == victim || legendary_script_depth ||
      !epic_destiny_death_knight_identity(victim) || GET_HIT(victim) <= 0)
    return false;
  old_hp = GET_HIT(victim);
  old_pos = GET_POS(victim);
  lethal = old_hp;
  if (combat_defensive_roll(ch, victim, lethal, dam_type) ||
      combat_legacy_lich_rejuvenation(ch, victim, lethal) ||
      combat_divine_sacrifice(ch, victim, lethal))
    return true;
  ++ch->destiny_hostile_depth;
  saved = epic_destiny_death_knight_survive(ch, victim, lethal, 0, false, TYPE_UNDEFINED);
  --ch->destiny_hostile_depth;
  if (saved)
    return true;
  GET_HIT(victim) = -11;
  combat_late_survival(ch, victim, &saved);
  if (saved)
    return true;
  update_pos_dam(victim);
  if (GET_HIT(victim) > 0)
  {
    if (GET_POS(victim) <= POS_DEAD)
      GET_POS(victim) = old_pos;
    return true;
  }
  GET_HIT(victim) = old_hp;
  GET_POS(victim) = old_pos;
  return false;
}

static int resolve_damage(struct char_data *, struct char_data *, int, int, int, int, unsigned int,
                          struct legendary_attack *, int);
static int resolve_damage_measured(struct char_data *, struct char_data *, int, int, int, int,
                                   unsigned int, struct legendary_attack *, int, int *, bool *);
/* Called only on the final direct damage packet, after normal mitigation. */
int oracle_waves_freeze_damage(struct char_data *ch, struct char_data *victim,
                               int dam, int w_type, int dam_type, unsigned int origin)
{
  if (!origin && dam > 0 && dam_type == DAM_COLD && ch && victim && ch != victim &&
      ch->char_specials.oracle_waves_freezing_pending &&
      ch->char_specials.oracle_waves_freezing_target == GET_ID(victim) &&
      ch->epic_spell_depth == 1 && ch->epic_cast_context == CAST_SPELL &&
      ch->epic_spell_context == w_type &&
      ch->char_specials.oracle_waves_freezing_ready <= time(NULL))
  {
    int bonus = CLASS_LEVEL(ch, CLASS_ORACLE) / 4;
    /* Flat resistance was already paid by the base hit; percentage cold
     * resistance or vulnerability must also scale the added cold damage. */
    if (bonus > 0)
      bonus = MAX(0, bonus - (int)((float)bonus * compute_damtype_reduction(victim, DAM_COLD, ch, w_type) / 100.0f));
    if (bonus > 0)
    {
      dam += bonus;
      ch->char_specials.oracle_waves_freezing_ready = time(NULL) + (PULSE_VIOLENCE / PASSES_PER_SEC);
    }
    ch->char_specials.oracle_waves_freezing_pending = FALSE;
  }
  return dam;
}
int oracle_nature_deal_damage(struct char_data *ch, struct char_data *victim, int amount)
{
  int dealt = 0;
  resolve_damage_measured(ch, victim, amount, TYPE_UNDEFINED, DAM_NEGATIVE, FALSE,
                          LEG_ORIGIN_NORMAL, NULL, -1, &dealt, NULL);
  return dealt;
}
int damage_with_origin(struct char_data *ch, struct char_data *victim, int dam, int w_type,
                       int dam_type, int offhand, unsigned int origin)
{
  return resolve_damage(ch, victim, dam, w_type, dam_type, offhand, origin, NULL, -1);
}
static int resolve_damage(struct char_data *ch, struct char_data *victim, int dam, int w_type,
                          int dam_type, int offhand, unsigned int origin,
                          struct legendary_attack *technique, int epic_credit)
{
  return resolve_damage_measured(ch,victim,dam,w_type,dam_type,offhand,origin,technique,epic_credit,NULL,NULL);
}
static int resolve_damage_measured(struct char_data *ch, struct char_data *victim, int dam, int w_type,
                                   int dam_type, int offhand, unsigned int origin,
                                   struct legendary_attack *technique, int epic_credit, int *dealt,
                                   bool *survived)
{
  char buf[MAX_INPUT_LENGTH] = {'\0'};
  char buf1[MAX_INPUT_LENGTH] = {'\0'};
  bool is_ranged = FALSE;
  struct affected_type af = {0};
  struct char_data *eidolon, *tch;
  int legendary_bonus = 0;

  if (dealt) *dealt=0;
  if (survived) *survived=false;

  /* this is just a dummy check */
  if (!ch)
    return 0;
  if (!victim)
    return 0;

  if (origin & LEG_ORIGIN_REDIRECT)
  {
    int shifted = MIN(MAX(0, dam), MAX(0, GET_HIT(victim) - 1));
    GET_HIT(victim) -= shifted;
    update_pos(victim);
    return shifted;
  }
  int origin_ceiling = MAX(0, dam);

  /* Capture whether this is self-inflicted damage (e.g. a per-round DoT such as
     acid fog, bleed, caustic blood) BEFORE the last_attacker rewrite below can
     reassign ch to the victim's last attacker.  Reflect effects like Energy
     Retort must not fire on self-damage, otherwise the reflected hit (and the
     attacker's own retort) can ping-pong between the two characters. */
  bool original_self_damage = (ch == victim);

  if (offhand == 2)
    is_ranged = TRUE;

  /* Deflective Screen: first hit each round reduced by 5 damage */
  if (dam > 0 && has_deflective_screen(victim) &&
      (affected_by_spell(victim, PSIONIC_FORCE_SCREEN) ||
       affected_by_spell(victim, PSIONIC_INERTIAL_ARMOR)))
  {
    if (!char_has_mud_event(victim, eDEFLECTIVE_SCREEN_HIT_THIS_ROUND))
    {
      int dr = get_deflective_screen_first_hit_dr(victim);
      dam = MAX(0, dam - dr);
      attach_mud_event(new_mud_event(eDEFLECTIVE_SCREEN_HIT_THIS_ROUND, victim, NULL),
                       10 * PASSES_PER_SEC);
    }
  }

  if (GET_POS(victim) <= POS_DEAD)
  { // delayed extraction
    if (PLR_FLAGGED(victim, PLR_NOTDEADYET) || MOB_FLAGGED(victim, MOB_NOTDEADYET))
      return (-1);
    /* This is a normal occurrence when combat continues briefly after death
       before raw_kill() can clear fighting status. Just stop the attacker
       from continuing to fight the corpse. */
    if (ch && FIGHTING(ch) == victim)
      stop_fighting(ch);
    return (-1);
  }

  if (ch->nr != real_mobile(DG_CASTER_PROXY) && ch != victim &&
      ROOM_FLAGGED(IN_ROOM(ch), ROOM_PEACEFUL))
  {
    send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
    return (0);
  }

  if (!ok_damage_shopkeeper(ch, victim) || MOB_FLAGGED(victim, MOB_NOKILL) ||
      !is_mission_mob(ch, victim))
  {
    send_to_char(ch, "This mob is protected.\r\n");
    if (FIGHTING(ch) && FIGHTING(ch) == victim)
      stop_fighting(ch);
    if (FIGHTING(victim) && FIGHTING(victim) == ch)
      stop_fighting(victim);
    return (0);
  }

  if (!IS_NPC(victim) && ((GET_LEVEL(victim) >= LVL_IMMORT) && PRF_FLAGGED(victim, PRF_NOHASSLE)))
    dam = 0; // immort protection

  if (victim != ch)
  {
    /* Only auto engage if both parties are unengaged. */
    if (GET_POS(ch) > POS_STUNNED && (FIGHTING(ch) == NULL) && (FIGHTING(victim) == NULL) &&
        !is_wall_spell(w_type)) // ch -> vict
      set_fighting(ch, victim);

    // vict -> ch
    if (GET_POS(victim) > POS_STUNNED && (FIGHTING(victim) == NULL) && !is_wall_spell(w_type))
    {
      set_fighting(victim, ch);
    }
    victim->last_attacker = ch;
  }
  else
  { // mainly for type_suffering, dying without awarding xp
    if (victim->last_attacker)
    {
      // Validate that last_attacker is still a valid character
      struct char_data *iter;
      bool valid_attacker = FALSE;

      // Check character_list for validity
      for (iter = character_list; iter; iter = iter->next)
      {
        if (iter == victim->last_attacker)
        {
          valid_attacker = TRUE;
          break;
        }
      }

      if (valid_attacker && IN_ROOM(victim->last_attacker) == IN_ROOM(victim))
        ch = victim->last_attacker;
      else
        victim->last_attacker = NULL; // Clear invalid reference
    }
  }

  /* pets leave if attacked, now with some protection from a toggle if you like */
  if (victim->master == ch)
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CAREFUL_PET))
    {
      send_to_char(ch, "That's one of your followers...  turn off your careful pet toggle to "
                       "attack that target...\r\n");
      stop_fighting(ch);
      return 0;
    }
    else
    {
      stop_follower(victim);
    }
  }

  /* pet attacking a master protection if toggled */
  if (ch->master == victim)
  {
    if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CAREFUL_PET))
    {
      stop_fighting(ch);
      return 0;
    }
  }

  /* pets attacking pets */
  if (ch->master && victim->master == ch->master)
  {
    if (!IS_NPC(victim->master) && PRF_FLAGGED(victim->master, PRF_CAREFUL_PET))
    {
      stop_fighting(ch);
      return 0;
    }
  }

  /* if target is in your group, you forfeit your position in the group -zusuk */
  if (GROUP(ch) && GROUP(victim) && GROUP(ch) == GROUP(victim) && ch != victim)
  {
    leave_group(ch);
  }

  if (!CONFIG_PK_ALLOWED)
  { // PK check
    check_killer(ch, victim);
    if (PLR_FLAGGED(ch, PLR_KILLER) && (ch != victim))
      dam = 0;
  }

  /* add to memory if applicable */
  if (MOB_FLAGGED(victim, MOB_MEMORY) && CAN_SEE(victim, ch))
  {
    if (!IS_NPC(ch))
    {
      remember(victim, ch);
    }
    else if (IS_PET(ch) && ch->master && IN_ROOM(ch->master) == IN_ROOM(ch) && !IS_NPC(ch->master))
      remember(victim, ch->master); // help curb pet-fodder methods
  }

  /* set to hunting if applicable */
  if (MOB_FLAGGED(victim, MOB_HUNTER) && CAN_SEE(victim, ch) && !HUNTING(victim))
  {
    if (!IS_NPC(ch))
    {
      HUNTING(victim) = ch;
    }
    else if (IS_PET(ch) && ch->master && IN_ROOM(ch->master) == IN_ROOM(ch) && !IS_NPC(ch->master))
      HUNTING(victim) = ch->master; // help curb pet-fodder methods
  }

  if (!IS_NPC(victim) && (eidolon = get_eidolon_in_room(victim)))
  {
    if (HAS_FEAT(victim, FEAT_LIFE_BOND) && PRF_FLAGGED(victim, PRF_LIFE_BOND))
    {
      act("$N steps in and takes the damage on your behalf.", FALSE, victim, 0, eidolon, TO_CHAR);
      act("You step in and take the damage on $n's behalf.", FALSE, victim, 0, eidolon, TO_VICT);
      act("$N steps in and takes the damage on $n's behalf.", FALSE, victim, 0, eidolon,
          TO_NOTVICT);
      victim = eidolon;
    }
  }

  /* modify damage: concealment, trelux leap, mirror image, energey absorb
       damage-type reduction, old-skool damage reduction, inertial barrier */
  dam = damage_handling_epic(ch, victim, dam, w_type, dam_type, offhand, epic_credit, origin); // modify damage
  if (dam == -1) // make sure message handling has been done!
    return 0;

  /* last word!  gonna die to this blow, SMACK the fool hard! */
  if (!origin && !IS_NPC(victim) && ((GET_HIT(victim) - dam) <= 0) && HAS_FEAT(victim, FEAT_LAST_WORD) &&
      affected_by_spell(victim, SKILL_DEFENSIVE_STANCE) &&
      !char_has_mud_event(victim, eLAST_WORD) && ch != victim)
  {
    act("\tWSensing the death blow targeting you, you unleash an attack of your own against"
        " \tn$N\tW!\tn",
        FALSE, victim, NULL, ch, TO_CHAR);
    act("$n \tRsensing death, unleashes a last attack!\tn", FALSE, victim, NULL, ch,
        TO_VICT | TO_SLEEP);
    act("$n sensing a \tWdeath blow\tn from $N, unleashes a final attack!\tn", FALSE, victim, NULL,
        ch, TO_NOTVICT);
    attach_mud_event(new_mud_event(eLAST_WORD, victim, NULL), (2 * SECS_PER_MUD_DAY));
    if (ch && victim && IN_ROOM(ch) == IN_ROOM(victim) && GET_POS(ch) > POS_DEAD)
      hit(victim, ch, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, FALSE);
    if (ch && victim && IN_ROOM(ch) == IN_ROOM(victim) && GET_POS(ch) > POS_DEAD)
      hit(victim, ch, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, FALSE);
  }

  if (combat_defensive_roll(ch, victim, dam, dam_type) ||
      combat_legacy_lich_rejuvenation(ch, victim, dam))
  {
    if (survived) *survived = true;
    return 0;
  }

  /* Aura of Desecration: empower unholy damage dealt by the blackguard */
  if (ch && dam > 0 && has_blackguard_aura_of_desecration(ch) && dam_type == DAM_UNHOLY)
  {
    dam = dam * 110 / 100; /* +10% */
  }

#if defined(CAMPAIGN_DL)
  if (IS_NPC(ch))
  {
    dam = MAX(MIN(dam, NPC_DAMAGE_CAP), 0); // damage cap
  }
  else
  {
    dam = MAX(MIN(dam, DAMAGE_CAP), 0); // damage cap
  }
#else
  dam = MAX(MIN(dam, 1499), 0); // damage cap
#endif

  /* Paladin Sacred Defender perk: Sanctuary - 10% damage reduction */
  if (!IS_NPC(victim))
  {
    int reduction = get_paladin_sanctuary_reduction(victim);
    if (reduction > 0)
    {
      dam = dam * (100 - reduction) / 100;
    }
  }

  if (dam > 0 && victim && IS_NPC(victim) && MOB_FLAGGED(victim, MOB_GOLEM) && victim->master &&
      !IS_NPC(victim->master))
  {
    int targeting_lattice_reduction = 0;
    int golem_safeguards_reduction = 0;

    if (ch && FIGHTING(victim->master) == ch)
      targeting_lattice_reduction = get_artificer_targeting_lattice_ii_rank(victim->master) * 5;

    if (is_spell_or_power(w_type) == 2 && w_type > 0 && w_type < NUM_SPELLS &&
        IS_SET(spell_info[w_type].routines, MAG_AREAS))
      golem_safeguards_reduction = get_artificer_golem_safeguards_rank(victim->master) * 5;

    if (targeting_lattice_reduction > 0)
      dam = dam * (100 - targeting_lattice_reduction) / 100;

    if (golem_safeguards_reduction > 0)
      dam = dam * (100 - golem_safeguards_reduction) / 100;
  }

  if (combat_divine_sacrifice(ch, victim, dam))
    dam = 0;

  /* Summoner Tier 3 perk: Life Link Enhancement */
  if (dam > 0 && IS_NPC(victim) && MOB_FLAGGED(victim, MOB_EIDOLON) && victim->master &&
      !IS_NPC(victim->master) && has_summoner_life_link_enhancement(victim->master))
  {
    struct char_data *summoner = victim->master;
    int transfer = dam / 2;

    if (transfer > 0 && GET_POS(summoner) > POS_DEAD)
    {
      dam -= transfer;
      clan_source_action(summoner, ch, CLAN_COMBAT_MITIGATE, victim, transfer);
      legendary_record_action(summoner, ch, LEG_ACTION_INTERCEPT, victim, transfer);
      GET_HIT(summoner) -= transfer;
      update_pos(summoner);

      if (CAN_SEE(summoner, victim))
        send_to_char(summoner, "Your life link absorbs %d damage from your eidolon!\r\n", transfer);
    }
  }

  if (dam > 1 && victim)
  {
    if (!IS_NPC(victim) && has_artificer_fortress_engine(victim))
    {
      struct char_data *golem = get_active_golem_follower(victim);
      int shared_damage = dam / 10;

      if (golem && IN_ROOM(golem) == IN_ROOM(victim) && GET_POS(golem) > POS_DEAD &&
          shared_damage > 0)
      {
        shared_damage = MIN(shared_damage, dam - 1);
        dam -= shared_damage;
        clan_source_action(golem, ch, CLAN_COMBAT_MITIGATE, victim, shared_damage);
        legendary_record_action(golem, ch, LEG_ACTION_INTERCEPT, victim, shared_damage);
        GET_HIT(golem) -= shared_damage;
        update_pos(golem);
        send_to_char(victim, "Fortress Engine diverts %d damage to your construct.\r\n",
                     shared_damage);
      }
    }
    else if (IS_NPC(victim) && MOB_FLAGGED(victim, MOB_GOLEM) && victim->master &&
             !IS_NPC(victim->master) && has_artificer_fortress_engine(victim->master) &&
             IN_ROOM(victim->master) == IN_ROOM(victim) && GET_POS(victim->master) > POS_DEAD)
    {
      int shared_damage = dam / 10;

      if (shared_damage > 0)
      {
        shared_damage = MIN(shared_damage, dam - 1);
        dam -= shared_damage;
        clan_source_action(victim->master, ch, CLAN_COMBAT_MITIGATE, victim, shared_damage);
        legendary_record_action(victim->master, ch, LEG_ACTION_INTERCEPT, victim, shared_damage);
        GET_HIT(victim->master) -= shared_damage;
        update_pos(victim->master);
        send_to_char(victim->master,
                     "Fortress Engine diverts %d damage from your construct to you.\r\n",
                     shared_damage);
      }
    }
  }

  /* Legendary wards resolve after ordinary defenses and sharing. Explicit
   * bonus packets are debited only here, after immunity/avoidance resolved. */
  if (origin & LEG_ORIGIN_BONUS)
    dam = MIN(dam, origin_ceiling);
  if (!origin && !original_self_damage) dam = final_batch_outgoing(ch, dam, w_type);
  dam = legendary_combat_packet(ch, victim, dam, w_type, dam_type, origin, technique,
                                &legendary_bonus);
#ifdef LEGENDARY_NATIVE_PROBE
  { /* Observation only: identical native HP mutation and death flow below. */
    extern void legendary_native_observe(struct char_data *, struct char_data *, int);
    legendary_native_observe(ch, victim, dam);
  }
#endif
  dam = bloodline_modify_damage(victim, dam, w_type, dam_type);
  dam = epic_third_intercept(ch,victim,dam,origin);
  clan_source_damage(ch, victim, dam, !origin);
  if (dam > 0 && IS_CASTING(victim)) victim->epic_manifest_damaged = TRUE;
  if (!original_self_damage) dam = class_recovery_absorb(victim, dam, w_type, offhand, origin);
  if(epic_destiny_undead_survive(ch,victim,dam,origin & ~LEG_ORIGIN_DESTINY,original_self_damage) ||
     epic_destiny_champion_survive(ch,victim,dam,origin & ~LEG_ORIGIN_DESTINY,original_self_damage) ||
     epic_destiny_death_knight_survive(ch,victim,dam,origin & ~LEG_ORIGIN_DESTINY,original_self_damage,w_type)) {
    if(survived) *survived=true;
    return 0;
  }
  dam = oracle_waves_freeze_damage(ch, victim, dam, w_type, dam_type, origin);
  /* Existing death-prevention abilities take precedence; spend durably first. */
  if (dam > 0 && GET_HIT(victim) > 0 && dam >= GET_HIT(victim) &&
      !IS_NPC(victim) && victim->player_specials &&
      victim->player_specials->saved.oracle_mystery == ORACLE_BONES &&
      CLASS_LEVEL(victim, CLASS_ORACLE) >= 20 && oracle_bones_spend(victim, 5, 1))
  {
    dam = GET_HIT(victim) - 1;
    if (survived) *survived = true;
    send_to_char(victim, "Your mystery defies death, leaving you at one hit point!\r\n");
  }
  if(dealt) *dealt=MIN(MAX(0,dam),MAX(0,GET_HIT(victim)));
  if (dam>0 && IS_NPC(victim) && victim->monster_regeneration &&
      ((dam_type==DAM_FIRE && (victim->monster_regen_bypass&1)) ||
       (dam_type==DAM_ACID && (victim->monster_regen_bypass&2)) ||
       (dam_type==DAM_COLD && (victim->monster_regen_bypass&4)) ||
       (dam_type==DAM_ELECTRIC && (victim->monster_regen_bypass&8)) ||
       (dam_type==DAM_SOUND && (victim->monster_regen_bypass&16))))
    victim->char_specials.monster_regen_suppressed_until=time(NULL)+12;
  GET_HIT(victim) -= dam;
  if (dam>0 && IS_NPC(victim) && IS_MOB(victim) && !victim->master && !MOB_FLAGGED(victim,MOB_SPEC) &&
      !MOB_FLAGGED(victim,MOB_HUNTS_TARGET) && IN_ROOM(victim)!=NOWHERE &&
      GET_HIT(victim)>=MAX(2,victim->monster_split_min_hp) &&
      ((dam_type==DAM_SLICE && (victim->monster_split_types&1)) ||
       (dam_type==DAM_PUNCTURE && (victim->monster_split_types&2)) ||
       (dam_type==DAM_ELECTRIC && (victim->monster_split_types&4)))) {
    struct char_data *split=read_mobile(GET_MOB_VNUM(victim),VIRTUAL);
    if (split) {
      int half=GET_HIT(victim)/2;
      split->monster_split_types=victim->monster_split_types; split->monster_split_min_hp=victim->monster_split_min_hp;
      split->monster_split_spawn=TRUE; GET_EXP(split)=0; GET_GOLD(split)=0;
      GET_HIT(victim)=half; GET_HIT(split)=half;
      GET_REAL_MAX_HIT(split)=GET_MAX_HIT(split)=MAX(half,GET_MAX_HIT(split));
      char_to_room(split,IN_ROOM(victim));
      act("$n splits into two creatures!",FALSE,victim,NULL,NULL,TO_ROOM);
      if (ch && ch!=victim && IN_ROOM(ch)==IN_ROOM(split) && GET_POS(ch)>POS_DEAD) set_fighting(split,ch);
    }
  }
  if (dam > 0 && ch && ch != victim && IS_NPC(victim) && victim->monster_blood_rage &&
      !affected_by_spell(victim, AFFECT_MONSTER_BLOOD_RAGE))
    victim->char_specials.monster_rage_pending = 1;
  if (!origin && dam > 0 && dam_type == DAM_FIRE && ch &&
      ch->epic_spell_context == w_type)
    oracle_flame_burning_hit(ch, victim, dam);
  if (!origin && ch && IS_EPIC_SPELL(w_type))
  {
    send_to_char(ch, "%s deals %d damage to %s.\r\n", spell_info[w_type].name, dam,
                 PERS(victim, ch));
    epic_spell_damage_effects(ch, victim, w_type, MAX(1, CASTER_LEVEL(ch)), dam);
  }

  if (dam > 0 && !IS_NPC(victim) && GROUP(victim) && is_spell_or_power(w_type) == 2)
  {
    struct group_data *group = GROUP(victim);
    struct char_data *best_artificer = NULL;
    struct char_data *k = NULL;
    struct iterator_data it;
    int best_rank = 0;

    for (k = (struct char_data *)merge_iterator(&it, group->members); k != NULL;
         k = (struct char_data *)next_in_list(&it))
    {
      int rank = 0;

      if (k == victim || IS_NPC(k) || IN_ROOM(k) != IN_ROOM(victim))
        continue;

      rank = get_artificer_aegis_protocol_rank(k);
      if (rank <= 0)
        continue;
      if (k->player_specials->saved.aegis_protocol_cooldown > time(0))
        continue;
      if (rank > best_rank)
      {
        best_rank = rank;
        best_artificer = k;
      }
    }

    if (best_artificer)
    {
      int shield = MAX(1, (GET_MAX_HIT(victim) * (best_rank * 3)) / 100);

      GET_HIT(victim) = MIN(GET_MAX_HIT(victim) + 50, GET_HIT(victim) + shield);
      best_artificer->player_specials->saved.aegis_protocol_cooldown = time(0) + 30;

      send_to_char(best_artificer,
                   "Aegis Protocol flares around %s, granting %d temporary hit points.\r\n",
                   GET_NAME(victim), shield);
      send_to_char(
          victim, "%s's Aegis Protocol cushions the spell impact with %d temporary hit points.\r\n",
          PERS(best_artificer, victim), shield);
    }
  }

  /* Blackguard: Soul Carapace - convert portion of incoming damage to temp HP */
  if (dam > 0 && !IS_NPC(victim))
  {
    apply_blackguard_soul_carapace(victim, dam);
  }

  /* Blackguard: Resilient Corruption - increment stacks when taking damage */
  if (dam > 0 && !IS_NPC(victim) && has_blackguard_resilient_corruption(victim))
  {
    increment_blackguard_resilient_corruption(victim);
  }

  combat_late_survival(ch, victim, survived);

  /* Blackguard: Graveborn Vigor triggers when bloodied */
  if (!IS_NPC(victim) && dam > 0 && GET_HIT(victim) > 0)
  {
    int hp_pct = (GET_HIT(victim) * 100) / MAX(1, GET_MAX_HIT(victim));
    if (hp_pct <= 50)
      trigger_blackguard_graveborn_vigor(victim);
  }

  /* Warlock: One with Patron - Dark One's Blessing triggers at 50% HP threshold */
  if (!IS_NPC(victim) && CLASS_LEVEL(victim, CLASS_WARLOCK) > 0 &&
      has_warlock_one_with_patron(victim) && dam > 0 && GET_HIT(victim) > 0)
  {
    int hp_pct = (GET_HIT(victim) * 100) / MAX(1, GET_MAX_HIT(victim));
    if (hp_pct <= 50 && !char_has_mud_event(victim, eWARLOCK_ONE_WITH_PATRON))
    {
      int blessing_rank_1 = get_warlock_dark_ones_blessing_1_bonus(victim);
      int blessing_rank_2 = get_warlock_dark_ones_blessing_2_bonus(victim);

      if (blessing_rank_1 > 0 || blessing_rank_2 > 0)
      {
        int temp_hp = (GET_CHA_BONUS(victim) + (GET_WARLOCK_LEVEL(victim) / 2)) * blessing_rank_1;
        temp_hp += blessing_rank_2;
        temp_hp += get_warlock_one_with_patron_temp_hp(victim); /* +5 bonus from One with Patron */

        if (temp_hp > 0)
        {
          GET_HIT(victim) = MIN(GET_MAX_HIT(victim) + 50, GET_HIT(victim) + temp_hp);
          send_to_char(
              victim,
              "\tY[Your patron's blessing at half strength grants you +%d temporary HP!]\tn\r\n",
              temp_hp);

          /* Set a 1 minute cooldown */
          attach_mud_event(new_mud_event(eWARLOCK_ONE_WITH_PATRON, victim, NULL),
                           60 * PASSES_PER_SEC);
        }
      }
    }
  }

  /* Blackguard: Sanguine Barrier - gain temp HP from damage dealt */
  if (!origin && dam > 0 && ch && !IS_NPC(ch))
  {
    apply_blackguard_sanguine_barrier(ch, MAX(0, dam - legendary_bonus));
  }

  /* Energy Retort (Perk): reflect level-based energy damage on melee hits while psychokinesis affect active */
  if (!origin && dam > 0 && has_energy_retort_perk(victim) && !is_ranged && !original_self_damage &&
      w_type != PSIONIC_ENERGY_RETORT)
  {
    if (affected_by_spell(victim, PSIONIC_FORCE_SCREEN) ||
        affected_by_spell(victim, PSIONIC_INERTIAL_ARMOR) ||
        affected_by_spell(victim, PSIONIC_ENERGY_RETORT))
    {
      int retort_dam = get_energy_retort_bonus_damage(victim);
      int retort_type = IS_NPC(victim) ? DAM_FORCE : GET_PSIONIC_ENERGY_TYPE(victim);
      damage(victim, ch, retort_dam, PSIONIC_ENERGY_RETORT, retort_type, FALSE);
    }
  }

  /* Perfect Tempo perk: Track that this character was hit this round */
  if (dam > 0 && !IS_NPC(victim) && has_bard_perfect_tempo(victim))
  {
    if (!char_has_mud_event(victim, ePERFECT_TEMPO_HIT_THIS_ROUND))
    {
      /* Attach event to track that they were hit this round (lasts 1 round) */
      attach_mud_event(new_mud_event(ePERFECT_TEMPO_HIT_THIS_ROUND, victim, NULL),
                       10 * PASSES_PER_SEC); /* ~1 round */
    }
  }

  /* Sacred Vengeance: Trigger when ally drops below 25% HP or dies */
  if (victim && !IS_NPC(victim) && GROUP(victim))
  {
    struct group_data *group = GROUP(victim);
    struct char_data *k = NULL;
    struct iterator_data it;
    int victim_hp_pct = (GET_HIT(victim) * 100) / MAX(1, GET_MAX_HIT(victim));
    bool trigger_vengeance = (GET_HIT(victim) <= 0 || victim_hp_pct < 25);

    if (trigger_vengeance)
    {
      for (k = (struct char_data *)merge_iterator(&it, group->members); k != NULL;
           k = (struct char_data *)next_in_list(&it))
      {
        if (!IS_NPC(k) && k != victim && IN_ROOM(k) == IN_ROOM(victim) &&
            has_paladin_sacred_vengeance(k) && !affected_by_spell(k, SKILL_SACRED_VENGEANCE))
        {
          struct affected_type af;
          new_affect(&af);
          af.spell = SKILL_SACRED_VENGEANCE;
          af.duration = 3; /* 3 rounds */
          af.location = APPLY_HITROLL;
          af.modifier = 4;
          af.bonus_type = BONUS_TYPE_SACRED;
          affect_to_char(k, &af);

          new_affect(&af);
          af.spell = SKILL_SACRED_VENGEANCE;
          af.duration = 3;
          af.location = APPLY_DAMROLL;
          af.modifier = 8;
          af.bonus_type = BONUS_TYPE_SACRED;
          affect_to_char(k, &af);

          send_to_char(
              k, "\tRYour fury ignites as %s falls! You gain +4 to hit and +8 to damage!\tn\r\n",
              PERS(victim, k));
          act("\tR$n's eyes blaze with righteous fury!\tn", FALSE, k, 0, 0, TO_ROOM);
        }
      }
    }
  }

  if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
  {
    CNDNSD(ch)->damage_inflicted += dam;
  }
  if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED) && CNDNSD(victim))
  {
    CNDNSD(victim)->damage_received += dam;
  }

  // check for life shield spell
  if (victim && ch != victim && IS_UNDEAD(ch) && affected_by_spell(victim, SPELL_LIFE_SHIELD))
  {
    int threshold = get_char_affect_modifier(victim, SPELL_LIFE_SHIELD, APPLY_SPECIAL);
    int lifedam = 0;
    struct affected_type *af = NULL;
    bool remove_spell = false;

    if (threshold > dam / 2)
    {
      threshold -= dam / 2;
    }
    else
    {
      threshold = dam / 2;
    }
    lifedam = dam / 2;
    damage(victim, ch, lifedam, SPELL_LIFE_SHIELD, DAM_HOLY, FALSE);
    for (af = victim->affected; af; af = af->next)
    {
      if (af->spell == SPELL_LIFE_SHIELD && af->location == APPLY_SPECIAL)
      {
        af->modifier -= threshold;
        if (af->modifier <= 0)
        {
          remove_spell = true;
          break;
        }
      }
    }
    if (remove_spell)
    {
      affect_from_char(victim, SPELL_LIFE_SHIELD);
    }
  }

  /* xp gain for damage, limiting it more -zusuk */
  int exp_to_give = GET_LEVEL(victim) * dam;
  if (CONFIG_MELEE_EXP_OPTION == 1) // reduced exp
    exp_to_give /= 2;
  else if (CONFIG_MELEE_EXP_OPTION == 2) // no exp
    exp_to_give = 0;

  if (ch != victim && GET_EXP(victim) && (GET_LEVEL(ch) - GET_LEVEL(victim)) <= 3 &&
      exp_to_give > 0)
  {
    if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_EIDOLON) && ch->master)
    {
      exp_to_give /= 2;
      gain_exp_from_damage(ch->master, exp_to_give, victim);
    }
    else
    {
      gain_exp_from_damage(ch, exp_to_give, victim);
    }
  }

  victim->epic_lethal_packet = dam > 0 && ch && ch != victim;
  if (!dam)
    update_pos(victim);
  else
    update_pos_dam(victim);
  victim->epic_lethal_packet = FALSE;
  epic_third_after_damage(ch,victim,dam,origin);

  if (dam)
  { // display damage done
    snprintf(buf1, sizeof(buf1), "[%d]", dam);
    snprintf(buf, sizeof(buf), "%5s", buf1);
    if (ch != victim)
      send_combat_roll_info(ch, "\tW%s\tn ", buf);
    send_combat_roll_info(victim, "\tR%s\tn ", buf);
  }

  if (DEBUGMODE)
  {
    send_to_char(victim,
                 "In damage() function, Position: %d, HP: %d, DAM: %d, Attacker %s, You: %s\r\n",
                 GET_POS(victim), GET_HIT(victim), dam, PERS(ch, victim), GET_NAME(victim));
    int weapon_type = w_type - TOP_ATTACK_TYPES;
    if (weapon_type < 0 || weapon_type >= NUM_ATTACK_TYPES)
    {
      send_to_char(ch, "Weapon-type: %d!!", weapon_type);
    }
    else
    {
      send_to_char(ch, "Weapon-type: %s", attack_hit_types[weapon_type]);
    }
    send_to_char(ch, ", Dam-type: %s, Offhand: %d (2==ranged)\r\n", damtypes[dam_type], offhand);
  }

  /** DAMAGE MESSAGES
      Two systems:
        1) skill_message:  these are called from file, if the damage being
           done is via a SKILL_ or SPELL_ missed attacks or death blows we
           should be using this function
        2) dam_message:  these are our backup messages, this function should
           be primarily used for weapon attacks (non-miss and non-deathblow)
   **/
  /* if our weapon type is -1 that means the damage is not from a weapon OR
     skill - an example is damage caused by being bucked off a mount */
  if (w_type != -1)
  {
    /* IS_WEAPON is simply defined as a 'normal' weapon-type value */
    if (!IS_WEAPON(w_type))
    {
      /* OK we now know this is not a weapon type, it should be either a
       SKILL_ or SPELL_ */
      if (!skill_message(dam, ch, victim, w_type, offhand))
      {
        /* somehow there is no SKILL_ or SPELL_ message for this damage
           so we have a fallback message here */
        act("$n winces in visible pain.", TRUE, victim, 0, 0, TO_ROOM);
        send_to_char(victim, "You wince in pain!\r\n");
        // if (FIGHTING(victim))
        // send_to_char(FIGHTING(victim), "%s winces in pain! %d\r\n", GET_NAME(victim), w_type);
      }

      /* we now should be handling damage done via weapons */
    }
    else
    {
      /* if the damage fails (miss) or the attack finishes the victim... */
      if (GET_POS(victim) == POS_DEAD || dam == 0)
      {
        if (!dam && is_ranged)
        { // miss with ranged = dam_message()
          dam_message(dam, ch, victim, w_type, offhand);
        }
        else if (!skill_message(dam, ch, victim, w_type, offhand))
        {
          /* no skill_message? try dam_message */
          dam_message(dam, ch, victim, w_type, offhand);
        }

        /* landed a normal weapon attack hit */
      }
      else
      {
        dam_message(dam, ch, victim, w_type, offhand);
      }
    }
  }
  else
  {
    /* w_type is -1, ideally shouldn't arrive here, but got a fallback msg */
    act("$n winces in visible pain...", TRUE, victim, 0, 0, TO_ROOM);
    send_to_char(victim, "You wince in pain!\r\n");
    // if (FIGHTING(victim))
    // send_to_char(FIGHTING(victim), "%s winces in pain! %d\r\n", GET_NAME(victim), w_type);
  }

  switch (GET_POS(victim))
  { // act() used in case someone is dead
  case POS_MORTALLYW:
    act("$n is mortally wounded, and will die soon, if not aided.", TRUE, victim, 0, 0, TO_ROOM);
    send_to_char(victim, "You are mortally wounded, and will die "
                         "soon, if not aided.\r\n");
    break;
  case POS_INCAP:
    act("$n is incapacitated and will slowly die, if not aided.", TRUE, victim, 0, 0, TO_ROOM);
    send_to_char(victim, "You are incapacitated and will slowly "
                         "die, if not aided.\r\n");
    break;
  case POS_STUNNED:
    act("$n is stunned, but will probably regain consciousness again.", TRUE, victim, 0, 0,
        TO_ROOM);
    send_to_char(victim, "You're stunned, but will probably regain "
                         "consciousness again.\r\n");
    break;
  case POS_DEAD:
    for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
    {
      if (victim == tch)
        continue;
      if (!IS_NPC(tch) && PRF_FLAGGED(tch, PRF_POST_COMBAT_BRIEF))
        tch->char_specials.post_combat_messages = true;
      act("$n is dead!  R.I.P.", FALSE, victim, 0, tch, TO_VICT);
    }
    send_to_char(victim, "You are dead!  Sorry...\r\n");
    break;
  default:
    if (dam > (GET_MAX_HIT(victim) / 4))
      send_to_char(victim, "\tYThat really did \tRHURT\tY!\tn\r\n");
    if (GET_HIT(victim) < (GET_MAX_HIT(victim) / 4))
    {
      send_to_char(victim, "\tnYou wish that your wounds would stop "
                           "\tRB\trL\tRE\trE\tRD\trI\tRN\trG\tn so much!\r\n");

      if (ch != victim && MOB_FLAGGED(victim, MOB_WIMPY)) // wimpy mobs
        /* mob dex check: mob_dex_bonus + 10 vs 1d20 */
        if ((GET_DEX_BONUS(victim) + 10) > dice(1, 20))
          if (GET_HIT(victim) > 0)
            if (!IS_CASTING(victim) && GET_POS(victim) >= POS_FIGHTING)
              if (IN_ROOM(ch) == IN_ROOM(victim) && !IS_CASTING(victim))
                perform_flee(victim);
    }
    if (!IS_NPC(victim) && GET_WIMP_LEV(victim) && (victim != ch) && // pc wimpy
        GET_HIT(victim) < GET_WIMP_LEV(victim) && GET_HIT(victim) > 0 &&
        IN_ROOM(ch) == IN_ROOM(victim) && !IS_CASTING(victim) && GET_POS(victim) >= POS_FIGHTING)
    {
      send_to_char(victim, "You wimp out, and attempt to flee!\r\n");
      perform_flee(victim);
    }
    break;
  } // end SWITCH

  // linkless, very abusable, so trying with this off
  /*
  if (!IS_NPC(victim) && !(victim->desc) && GET_POS(victim) > POS_STUNNED) {
    perform_flee(victim);
    if (!FIGHTING(victim)) {
      act("$n is rescued by divine forces.", FALSE, victim, 0, 0, TO_ROOM);
      GET_WAS_IN(victim) = IN_ROOM(victim);
      char_from_room(victim);
      char_to_room(victim, 0);
    }
  }
   */

  // too hurt to continue
  if (GET_POS(victim) <= POS_STUNNED && FIGHTING(victim) != NULL)
    stop_fighting(victim);

  /* Poison suffering is not an attack made by the poisoned character.
   * Use the original source: kill-credit attribution may have reassigned ch. */
  if (!(original_self_damage && w_type == SPELL_POISON) &&
      (AFF_FLAGGED(ch, AFF_INVISIBLE) || AFF_FLAGGED(ch, AFF_HIDE)))
    appear(ch, FALSE);

  if (GET_POS(victim) == POS_DEAD) // victim died
  {
    /* psionic assimilate affect */
    if (w_type == PSIONIC_ASSIMILATE)
    {
      /* if we have this affection, remove it first so it doesn't restack */
      if (affected_by_spell(ch, PSIONIC_ASSIMILATE))
        GET_HIT(ch) -= get_char_affect_modifier(ch, PSIONIC_ASSIMILATE, APPLY_HIT);
      GET_HIT(ch) = MAX(1, GET_HIT(ch));
      affect_from_char(ch, PSIONIC_ASSIMILATE);

      /* ok now build the affection */
      new_affect(&af);
      af.spell = PSIONIC_ASSIMILATE;
      af.location = APPLY_HIT;
      af.modifier = 4 * GET_LEVEL(victim);
      af.duration = 900;
      af.bonus_type = BONUS_TYPE_CIRCUMSTANCE; /* stacks */
      GET_HIT(ch) += af.modifier + GET_LEVEL(victim);
      affect_to_char(ch, &af); /* apply affection! */

      /* message for flavor */
      act("You fully assimilate the form of $N gaining some of $S power.", false, ch, 0, victim,
          TO_CHAR);
      act("$n fully assimilates your form, gaining some of your power.", false, ch, 0, victim,
          TO_VICT);
      act("$n fully assimilates the form of $N gaining some of $S power.", false, ch, 0, victim,
          TO_NOTVICT);
    }

    if (w_type == ABILITY_DEATHLESS_TOUCH)
    {
      ch->char_specials.deathless_touch = true;
      send_to_char(ch, "Your deathless touch awakens necromatic energy in your undead arm.\r\n"
                       "The next time you cast animate dead or greater animation, your undead "
                       "follower will have increased stats.\r\n");
    }

    /* Warlock Dark One's Blessing I/II: Gain temporary HP when reducing enemy to 0 HP */
    if (!origin && ch && !IS_NPC(ch) && CLASS_LEVEL(ch, CLASS_WARLOCK) > 0 && victim && !IS_NPC(victim))
    {
      int blessing_rank_1 = get_warlock_dark_ones_blessing_1_bonus(ch);
      int blessing_rank_2 = get_warlock_dark_ones_blessing_2_bonus(ch);

      if (blessing_rank_1 > 0 || blessing_rank_2 > 0)
      {
        int temp_hp = (GET_CHA_BONUS(ch) + (GET_WARLOCK_LEVEL(ch) / 2)) * blessing_rank_1;
        temp_hp += blessing_rank_2;

        if (temp_hp > 0)
        {
          /* Award temporary HP (capped at max HP + 50) */
          GET_HIT(ch) = MIN(GET_MAX_HIT(ch) + 50, GET_HIT(ch) + temp_hp);

          send_to_char(ch, "\tY[Dark One's Blessing grants you +%d temporary HP!]\tn\r\n", temp_hp);
        }
      }
    }

    return (dam_killed_vict(ch, victim));
  }

  if (dam > 0 && ch && victim && !original_self_damage)
    monster_distraction_damage(ch, victim);
  return (dam);
}

/* Use a local combat profile, preserving the equipped object and its bonuses. */
static bool empty_launcher_melee_profile(struct char_data *ch, struct obj_data **weapon,
                                         struct obj_data *profile, int attack_type)
{
  int melee_type;
  if (attack_type != ATTACK_TYPE_PRIMARY && attack_type != ATTACK_TYPE_OFFHAND &&
      attack_type != ATTACK_TYPE_TWOHAND && attack_type != ATTACK_TYPE_PRIMARY_SNEAK &&
      attack_type != ATTACK_TYPE_OFFHAND_SNEAK)
    return FALSE;
  if (!(melee_type = ranged_weapon_melee_type(ch, *weapon)) || melee_type == WEAPON_TYPE_HOOPAK ||
      ranged_ammunition(ch))
    return FALSE;
  *profile = **weapon;
  GET_OBJ_VAL(profile, 0) = melee_type;
  GET_OBJ_VAL(profile, 1) = weapon_list[melee_type].numDice;
  GET_OBJ_VAL(profile, 2) = weapon_list[melee_type].diceSize;
  GET_OBJ_VAL(profile, 3) =
      melee_type == WEAPON_TYPE_WHIP ? TYPE_WHIP - TYPE_HIT : TYPE_POUND - TYPE_HIT;
  *weapon = profile;
  return TRUE;
}

/* you are going to arrive here from an attack, or viewing mode
 * We have two functions: compute_hit_damage() and compute_damage_bonus() that
 * both basically will compute how much damage a given hit will do or display
 * how much damage potential you have (attacks command).  What is the difference?
 *   Compute_hit_damage() basically calculates bonus damage that will not be
 * displayed, compute_damage_bonus() calculates bonus damage that will be
 * displayed.  compute_hit_damage() always calls compute_damage_bonus() */

/* #define MODE_NORMAL_HIT       0
   #define MODE_DISPLAY_PRIMARY  2
   #define MODE_DISPLAY_OFFHAND  3
   #define MODE_DISPLAY_RANGED   4
 * Valid attack_type(s) are:
 *   ATTACK_TYPE_PRIMARY       : Primary hand attack.
 *   ATTACK_TYPE_OFFHAND       : Offhand attack.
 *   ATTACK_TYPE_RANGED        : Ranged attack.
 *   ATTACK_TYPE_UNARMED       : Unarmed attack.
 *   ATTACK_TYPE_TWOHAND       : Two-handed weapon attack.
 *   ATTACK_TYPE_PRIMARY_SNEAK : impromptu sneak attack, primary hand
 *   ATTACK_TYPE_OFFHAND_SNEAK : impromptu sneak attack, offhand */
/* using w_type -1 as a display mode */
int compute_damage_bonus(struct char_data *ch, struct char_data *vict, struct obj_data *wielded,
                         int w_type, int mod, int mode, int attack_type)
{
  struct obj_data *ammo = attack_type == ATTACK_TYPE_RANGED ? ranged_ammunition(ch) : NULL;
  int dambonus = mod;
  if(attack_type!=ATTACK_TYPE_ELDRITCH_BLAST && attack_type!=ATTACK_TYPE_PSIONICS &&
      !is_evolution_attack(attack_type) && !ch->char_specials.ranged_touch_roll)
    dambonus+=epic_destiny_bonus(ch,ED_DAMAGE,0);
  legendary_foundations_refresh(ch);
  bool display_mode = FALSE;
  int str_bonus = GET_STR_BONUS(ch);
  int targeting_lattice_bonus = 0;
  char strength[200];

  if (w_type == -1)
    display_mode = TRUE;

  /* redundancy necessary due to sometimes arriving here without going through
   * compute_hit_damage()*/
  if (attack_type == ATTACK_TYPE_UNARMED || is_evolution_attack(attack_type) || IS_WILDSHAPED(ch) ||
      IS_MORPHED(ch))
    wielded = NULL;
  else
    wielded = get_wielded(ch, attack_type);

  struct obj_data melee_profile;
  bool empty_launcher = empty_launcher_melee_profile(ch, &wielded, &melee_profile, attack_type);
  if (empty_launcher)
  {
    dambonus -= 4;
    if (display_mode)
      send_to_char(ch, "Empty ranged weapon used in melee: -4 damage\r\n");
  }

  if (wielded && is_using_light_weapon(ch, wielded) && OBJ_FLAGGED(wielded, ITEM_AGILE))
  {
    str_bonus = MAX(get_agile_weapon_dex_bonus(ch), GET_STR_BONUS(ch));
    sprintf(strength, "Dexterity (Agile Weapon)");
  }
  else
  {
    sprintf(strength, "Strength");
  }

  if (wielded && GET_WEAPON_TYPE(wielded) >= 0 && GET_WEAPON_TYPE(wielded) < NUM_WEAPON_TYPES &&
      ORACLE_HAS_BATTLE_REVELATION(ch, ORACLE_BATTLE_WEAPON_MASTERY) &&
      ch->player_specials->saved.oracle_weapon_family ==
        weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily + 1)
    dambonus += CLASS_LEVEL(ch, CLASS_ORACLE) >= 15 ? 2 : 1;

  /* damroll (should be mostly just gear, spell affections) */
  dambonus += GET_DAMROLL(ch);
  if(attack_type!=ATTACK_TYPE_ELDRITCH_BLAST && attack_type!=ATTACK_TYPE_PSIONICS &&
      !is_evolution_attack(attack_type) && !ch->char_specials.ranged_touch_roll)
  {
    int destiny_insight=epic_destiny_death_knight_insight(ch,true);
    if(destiny_insight)
      dambonus += epic_typed_increment(ch,APPLY_DAMROLL,0,BONUS_TYPE_INSIGHT,destiny_insight);
  }
  dambonus += final_batch_bonus(ch, APPLY_DAMROLL);
  if (wielded && (GET_OBJ_TYPE(wielded) == ITEM_WEAPON || GET_OBJ_TYPE(wielded) == ITEM_FIREWEAPON))
    dambonus += class_rhythm_bonus(ch, APPLY_DAMROLL);

  /* Blackguard's Reprisal: consume and apply next-attack damage bonus */
  if (!display_mode && !IS_NPC(ch) && affected_by_spell(ch, AFFECT_BLACKGUARD_REPRISAL))
  {
    int reprisal = get_blackguard_reprisal_damage_bonus(ch, vict);
    if (reprisal > 0)
    {
      dambonus += reprisal;
      affect_from_char(ch, AFFECT_BLACKGUARD_REPRISAL);
      send_to_char(ch, "\tDYour reprisal strikes with amplified malice! (+%d)\tn\r\n", reprisal);
    }
  }
  if (display_mode)
    send_to_char(ch, "Damroll: \tR%d\tn\r\n", GET_DAMROLL(ch));

  if (vict && IS_NPC(ch) && MOB_FLAGGED(ch, MOB_GOLEM) && ch->master && !IS_NPC(ch->master) &&
      FIGHTING(ch->master) == vict)
  {
    targeting_lattice_bonus = get_artificer_targeting_lattice_i_rank(ch->master);
    targeting_lattice_bonus += get_artificer_targeting_lattice_ii_rank(ch->master);
    if (targeting_lattice_bonus > 0)
    {
      dambonus += targeting_lattice_bonus;
      if (display_mode)
        send_to_char(ch, "Targeting Lattice: \tR+%d\tn\r\n", targeting_lattice_bonus);
    }
  }

  if (vict && IS_NPC(ch) && MOB_FLAGGED(ch, MOB_GOLEM) && ch->master && !IS_NPC(ch->master) &&
      has_artificer_arcana_siege_frame(ch->master) &&
      (GET_DR(vict) != NULL || GET_SPELL_RES(vict) > 0))
  {
    dambonus += 2;
    if (display_mode)
      send_to_char(ch, "Arcana Siege Frame: \tR+2\tn\r\n");
  }

  if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_GOLEM) && ch->master && !IS_NPC(ch->master))
  {
    int construct_tuning_ii_bonus = get_artificer_construct_tuning_ii_rank(ch->master);

    if (construct_tuning_ii_bonus > 0)
    {
      dambonus += construct_tuning_ii_bonus;
      if (display_mode)
        send_to_char(ch, "Construct Tuning II: \tR+%d\tn\r\n", construct_tuning_ii_bonus);
    }
  }

  if (HAS_REAL_FEAT(ch, FEAT_DRAGONBORN_FURY) && (GET_HIT(ch) * 2) < GET_MAX_HIT(ch))
  {
    dambonus += 2;
    if (display_mode)
      send_to_char(ch, "Dragonborn Fury: \tR2\tn\r\n");
  }

  /* Blackguard Profane Might: Vile Strike, Cruel Momentum, Brutal Oath, Profane Weapon Bond rider */
  if (!IS_NPC(ch))
  {
    int vile = get_blackguard_vile_strike_damage(ch, vict);
    if (vile > 0)
    {
      dambonus += vile;
      if (display_mode)
        send_to_char(ch, "Vile Strike: \tR+%d\tn\r\n", vile);
    }

    {
      int cm = get_blackguard_cruel_momentum_damage(ch);
      if (cm > 0)
      {
        dambonus += cm;
        if (display_mode)
          send_to_char(ch, "Cruel Momentum: \tR+%d\tn\r\n", cm);
      }
    }

    if (vict)
    {
      int bo = get_blackguard_brutal_oath_bonus(ch, vict);
      if (bo > 0)
      {
        dambonus += bo;
        if (display_mode)
          send_to_char(ch, "Brutal Oath (damage): \tR+%d\tn\r\n", bo);
      }
    }

    /* Profane Weapon Bond: minor profane rider damage while active */
    if (affected_by_spell(ch, AFFECT_BLACKGUARD_PROFANE_WEAPON_BOND))
    {
      int bond_bonus = dice(1, 4);
      dambonus += bond_bonus;
      if (display_mode)
        send_to_char(ch, "Profane Weapon Bond: \tR1d4 (%d)\tn\r\n", bond_bonus);
    }

    /* Soul Rend: extra 2d6 damage vs good outsiders/undead */
    if (vict)
    {
      int soul_rend_bonus = get_blackguard_soul_rend_bonus(ch, vict);
      if (soul_rend_bonus > 0)
      {
        int sr_dam = dice(soul_rend_bonus, 6);
        dambonus += sr_dam;
        if (display_mode)
          send_to_char(ch, "Soul Rend: \tR%dd6 (%d)\tn\r\n", soul_rend_bonus, sr_dam);
      }
    }

    /* Dark Revelation: +2d6 damage vs lored target (once per combat) */
    if (!display_mode && vict && IS_NPC(vict) &&
        ch->char_specials.dark_revelation_mob_rnum != NOBODY &&
        ch->char_specials.dark_revelation_mob_rnum == GET_MOB_RNUM(vict) &&
        !ch->char_specials.dark_revelation_used)
    {
      int dark_rev_dam = dice(2, 6);
      dambonus += dark_rev_dam;
      ch->char_specials.dark_revelation_used = TRUE;
      if (display_mode)
        send_to_char(ch, "Dark Revelation: \tR2d6 (%d)\tn\r\n", dark_rev_dam);
      send_to_char(ch, "\tY[Your patron's insight guides your strike! +2d6 damage]\tn\r\n");
    }
  }

  if (ch && vict && HAS_REAL_FEAT(ch, FEAT_BLOODHUNT) && (GET_HIT(vict) * 2) < GET_MAX_HIT(vict))
  {
    dambonus += 1;
    if (display_mode)
      send_to_char(ch, "Bloodhunt: \tR1\tn\r\n");
  }

  if (affected_by_aura_of_sin(ch))
  {
    dambonus++;
    if (display_mode)
      send_to_char(ch, "Aura of Sin: \tR1\tn\r\n");
  }

  if (affected_by_aura_of_faith(ch))
  {
    dambonus++;
    if (display_mode)
      send_to_char(ch, "Aura of Faith: \tR1\tn\r\n");
  }
  if (HAS_REAL_FEAT(ch, FEAT_FURY_OF_THE_SMALL) && vict && GET_SIZE(ch) < GET_SIZE(vict))
  {
    dambonus += 2;
    if (display_mode)
      send_to_char(ch, "Fury of the Small: \tR2\tn\r\n");
  }

  if (wielded && HAS_FEAT(ch, FEAT_FAVOR_OF_DARKNESS))
  {
    dambonus += 1;
    if (display_mode)
      send_to_char(ch, "Favor of Darkness: \tR+1\tn\r\n");
  }

  if (is_evolution_attack(attack_type) && HAS_EVOLUTION(ch, EVOLUTION_IMPROVED_DAMAGE))
  {
    dambonus += HAS_EVOLUTION(ch, EVOLUTION_IMPROVED_DAMAGE);
    if (display_mode)
      send_to_char(ch, "Evolution (Improved Damage): \tR%d\tn\r\n",
                   HAS_EVOLUTION(ch, EVOLUTION_IMPROVED_DAMAGE));
  }
  if (attack_type == ATTACK_TYPE_PRIMARY_EVO_TENTACLE && HAS_EVOLUTION(ch, EVOLUTION_CONSTRICT))
  {
    dambonus += 4;
    if (display_mode)
      send_to_char(ch, "Evolution (Constrict): \tR+4\tn\r\n");
  }

  if (AFF_FLAGGED(ch, AFF_SICKENED))
  {
    dambonus -= 2;
    if (display_mode)
      send_to_char(ch, "Sickened Status: \tR-2\tn\r\n");
  }

  if (is_judgement_possible(ch, vict, INQ_JUDGEMENT_DESTRUCTION))
  {
    dambonus += get_judgement_bonus(ch, INQ_JUDGEMENT_DESTRUCTION);
    if (display_mode)
      send_to_char(ch, "Judgement of Destruction: \tR%d\tn\r\n",
                   get_judgement_bonus(ch, INQ_JUDGEMENT_DESTRUCTION));
  }

  /* Inquisitor Studied Target: +damage vs marked target */
  if (mode == MODE_NORMAL_HIT && vict && !IS_NPC(ch) && is_inquisitor_studied_target(ch, vict))
  {
    int studied_bonus = get_inquisitor_studied_target_bonus(ch);
    if (studied_bonus > 0)
    {
      dambonus += studied_bonus;
      if (display_mode)
        send_to_char(ch, "Studied Target: \tR%d\tn\r\n", studied_bonus);
    }
  }

  /* Inquisitor Enhanced Bane perk: +1 damage per rank against judged targets */
  if (vict && !IS_NPC(ch) && has_perk(ch, PERK_INQUISITOR_ENHANCED_BANE))
  {
    int enhanced_bane_damage = get_inquisitor_enhanced_bane_damage(ch);
    if (enhanced_bane_damage > 0)
    {
      dambonus += enhanced_bane_damage;
      if (display_mode)
        send_to_char(ch, "Enhanced Bane (damage): \tR%d\tn\r\n", enhanced_bane_damage);
    }
  }

  /* Inquisitor Favored Enemy Enhancement: +2 per rank against chosen creature types */
  if (vict && !IS_NPC(ch))
  {
    int favored_enemy_damage = get_inquisitor_favored_enemy_attack_bonus(ch, vict);
    if (favored_enemy_damage > 0)
    {
      dambonus += favored_enemy_damage;
      if (display_mode)
        send_to_char(ch, "Favored Enemy Enhancement (damage): \tR%d\tn\r\n", favored_enemy_damage);
    }
  }

  /* Inquisitor Ambush Predator: 3d6 damage on first attack if target hasn't acted or is unaware */
  if (vict && !IS_NPC(ch) && can_use_inquisitor_ambush_predator(ch, vict))
  {
    /* Check if this is the first attack (stored in a flag or affect) */
    if (!affected_by_spell(ch, AFFECT_INQUISITOR_AMBUSH_USED))
    {
      int ambush_damage = dice(3, 6);
      dambonus += ambush_damage;

      /* Mark as used so it only triggers once per combat */
      struct affected_type af;
      new_affect(&af);
      af.spell = AFFECT_INQUISITOR_AMBUSH_USED;
      af.duration = 10; /* Combat duration */
      affect_to_char(ch, &af);

      if (display_mode)
        send_to_char(ch, "Ambush Predator: \tR3d6 (%d)\tn\r\n", ambush_damage);
    }
  }

  /* Inquisitor Righteous Strike perk: 2d6 per rank if spell was cast within last round */
  if (vict && !IS_NPC(ch) && has_inquisitor_righteous_strike(ch) &&
      ch->player_specials->inq_righteous_strike_rounds > 0)
  {
    int righteous_dice = get_inquisitor_righteous_strike_dice(ch);
    if (righteous_dice > 0)
    {
      int righteous_damage = dice(righteous_dice * 2, 6);

      dambonus += righteous_damage;
      ch->player_specials->inq_righteous_strike_rounds--; /* Consume the bonus after use */
      if (display_mode)
        send_to_char(ch, "Righteous Strike (\tC%dd6\tn): \tR%d\tn\r\n", righteous_dice * 2,
                     righteous_damage);
    }
  }

  // Dragon champion level 3 abil: +1 hitroll +2 damage
  if (HAS_DRAGON_BOND_ABIL(ch, 3, DRAGON_BOND_CHAMPION) && is_riding_dragon_mount(ch))
  {
    dambonus += 2;
    if (display_mode)
      send_to_char(ch, "Dragon Champion Bonus: \tR+2\tn\r\n");
  }

  // dragon rider united we stand: dragon portion
  if (IS_NPC(ch) && is_dragon_rider_mount(ch) && RIDDEN_BY(ch) &&
      is_riding_dragon_mount(RIDDEN_BY(ch)) && HAS_FEAT(RIDDEN_BY(ch), FEAT_UNITED_WE_STAND))
  {
    dambonus += 4;
    if (display_mode)
      send_to_char(ch, "United We Stand Bonus: \tR+4\tn\r\n");
  }
  // dragon rider united we stand: player portion
  if (!IS_NPC(ch) && is_riding_dragon_mount(ch) && HAS_FEAT(ch, FEAT_UNITED_WE_STAND))
  {
    dambonus += 4;
    if (display_mode)
      send_to_char(ch, "United We Stand Bonus: \tR+4\tn\r\n");
  }

  /* strength bonus */
  switch (attack_type)
  {
  case ATTACK_TYPE_PRIMARY:
  case ATTACK_TYPE_PRIMARY_SNEAK:
    if (affected_by_spell(ch, SKILL_DRHRT_CLAWS))
    {
      dambonus += str_bonus;
      if (display_mode)
        send_to_char(ch, "%s from Claws: \tR%d\tn\r\n", strength, str_bonus);
    }
    else if (str_bonus >= 0 && !IS_WILDSHAPED(ch) && !IS_MORPHED(ch) && GET_EQ(ch, WEAR_WIELD_2H) &&
             !is_using_double_weapon(ch) && !OBJ_FLAGGED(wielded, ITEM_AGILE))
    {
      dambonus += str_bonus * 3 / 2; /* 2handed weapon */
      if (display_mode)
        send_to_char(ch, "%s from 2Hand Weapon: \tR%d\tn\r\n", strength, str_bonus * 3 / 2);
    }
    else if (hands_available(ch) > 0 && !(wielded && GET_OBJ_TYPE(wielded) == ITEM_WEAPON &&
                                          GET_WEAPON_TYPE(wielded) == WEAPON_TYPE_QUARTERSTAFF))
    {
      dambonus += str_bonus + 2; /* one handed weapon held in two hands because of empty off hand */
      if (display_mode)
        send_to_char(ch, "%s from 1Hand Weapon, free offhand: \tR%d\tn\r\n", strength,
                     str_bonus + 2);
    }
    /*
    else if (GET_EQ(ch, WEAR_WIELD_2H))
    {
      if (display_mode)
        send_to_char(ch, "Two-hand strength bonus: \tR%d\tn\r\n", str_bonus * 3 / 2);
      dambonus += str_bonus * 3 / 2; // 2handed weapon
    }
    */
    else
    {
      dambonus += str_bonus;
      if (display_mode)
        send_to_char(ch, "%s bonus: \tR%d\tn\r\n", strength, str_bonus);
    }
    if (wielded && wielded->tinker_bonus > 0)
    {
      dambonus += wielded->tinker_bonus;
      if (display_mode)
        send_to_char(ch, "Tinker bonus: \tR1\tn\r\n");
    }
    break;

  case ATTACK_TYPE_OFFHAND:
  case ATTACK_TYPE_OFFHAND_SNEAK:
    dambonus += str_bonus / 2;
    if (display_mode)
      send_to_char(ch, "Offhand %s bonus: \tR%d\tn\r\n", strength, str_bonus / 2);
    if (wielded && wielded->tinker_bonus > 0)
    {
      dambonus += wielded->tinker_bonus;
      if (display_mode)
        send_to_char(ch, "Tinker bonus: \tR1\tn\r\n");
    }
    break;

  case ATTACK_TYPE_RANGED:

    if (is_throwing_weapon(ch, wielded))
    {
      dambonus += str_bonus;
      if (display_mode)
        send_to_char(ch, "Thrown weapon strength bonus: %d\r\n", str_bonus);
    }
    else
    {
      /* strength penalties DO apply to ranged weapons */
      if (str_bonus <= 0)
      {
        dambonus += str_bonus;
        if (display_mode)
          send_to_char(ch, "ranged strength penalty: \tR%d\tn\r\n", GET_STR_BONUS(ch));
      }
      else
      {
        /* some ranged weapons get various strength bonus */
        if (wielded)
        {
          if (OBJ_FLAGGED(wielded, ITEM_ADAPTIVE))
            dambonus += str_bonus * 1.5;
          else
          {
            switch (GET_OBJ_VAL(wielded, 0))
            {
            case WEAPON_TYPE_LONG_BOW:
            case WEAPON_TYPE_SHORT_BOW:
              if (display_mode)
                send_to_char(ch, "Bow strength bonus: \tR%d\tn\r\n", str_bonus);
              dambonus += str_bonus;
              break;
            case WEAPON_TYPE_COMPOSITE_SHORTBOW:
            case WEAPON_TYPE_COMPOSITE_LONGBOW:
              if (display_mode)
                send_to_char(ch, "Comp bow (1) bonus: \tR%d\tn\r\n", MIN(1, str_bonus));
              dambonus += MIN(1, str_bonus);
              break;
            case WEAPON_TYPE_COMPOSITE_LONGBOW_2:
            case WEAPON_TYPE_COMPOSITE_SHORTBOW_2:
              if (display_mode)
                send_to_char(ch, "Comp bow (2) bonus: \tR%d\tn\r\n", MIN(2, str_bonus));
              dambonus += MIN(2, str_bonus);
              break;
            case WEAPON_TYPE_COMPOSITE_LONGBOW_3:
            case WEAPON_TYPE_COMPOSITE_SHORTBOW_3:
              if (display_mode)
                send_to_char(ch, "Comp bow (3) bonus: \tR%d\tn\r\n", MIN(3, str_bonus));
              dambonus += MIN(3, str_bonus);
              break;
            case WEAPON_TYPE_COMPOSITE_LONGBOW_4:
            case WEAPON_TYPE_COMPOSITE_SHORTBOW_4:
              if (display_mode)
                send_to_char(ch, "Comp bow (4) bonus: \tR%d\tn\r\n", MIN(4, str_bonus));
              dambonus += MIN(4, str_bonus);
              break;
            case WEAPON_TYPE_COMPOSITE_LONGBOW_5:
            case WEAPON_TYPE_COMPOSITE_SHORTBOW_5:
              if (display_mode)
                send_to_char(ch, "Comp bow (5) bonus: \tR%d\tn\r\n", MIN(5, str_bonus));
              dambonus += MIN(5, str_bonus);
              break;
            case WEAPON_TYPE_SLING:
              if (display_mode)
                send_to_char(ch, "Sling strength bonus: \tR%d\tn\r\n", str_bonus);
              dambonus += str_bonus;
              break;
            default:
              break; /* nope, no bonus */
            }
          }
        }
      }
    }

    if (vict)
    {
      if (point_blank_shot_bonus(ch, vict))
      {
        if (display_mode)
          send_to_char(ch, "Point Blank Shot bonus: \tR1\tn\r\n");
        dambonus++;
      }
    }
    if (wielded && wielded->tinker_bonus > 0)
    {
      dambonus += wielded->tinker_bonus;
      if (display_mode)
        send_to_char(ch, "Tinker bonus: \tR1\tn\r\n");
    }
    break;

  case ATTACK_TYPE_UNARMED:
    if (display_mode)
      send_to_char(ch, "Unarmed %s bonus: \tR%d\tn\r\n", strength, str_bonus);
    dambonus += str_bonus;
    break;

  case ATTACK_TYPE_TWOHAND:
    if (wielded && OBJ_FLAGGED(wielded, ITEM_AGILE))
      break;
    if (display_mode)
      send_to_char(ch, "Two-hand strength bonus: \tR%d\tn\r\n", str_bonus * 3 / 2);
    dambonus += str_bonus * 3 / 2; /* 2handed weapon */
    if (wielded && wielded->tinker_bonus > 0)
    {
      dambonus += wielded->tinker_bonus * 2;
      if (display_mode)
        send_to_char(ch, "Two Handed tinker bonus: \tR2\tn\r\n");
    }
    break;

  case ATTACK_TYPE_PRIMARY_EVO_BITE:
  case ATTACK_TYPE_PRIMARY_EVO_CLAWS:
  case ATTACK_TYPE_PRIMARY_EVO_HOOVES:
  case ATTACK_TYPE_PRIMARY_EVO_PINCERS:
  case ATTACK_TYPE_PRIMARY_EVO_STING:
  case ATTACK_TYPE_PRIMARY_EVO_TAIL_SLAP:
  case ATTACK_TYPE_PRIMARY_EVO_TENTACLE:
  case ATTACK_TYPE_PRIMARY_EVO_WING_BUFFET:
  case ATTACK_TYPE_PRIMARY_EVO_GORE:
  case ATTACK_TYPE_PRIMARY_EVO_RAKE:
    if (display_mode)
      send_to_char(ch, "%s bonus: \tR%d\tn\r\n", attack_types[attack_type], str_bonus / 2);
    dambonus += str_bonus / 2;
    break;

  case ATTACK_TYPE_PRIMARY_EVO_REND:
  case ATTACK_TYPE_PRIMARY_EVO_TRAMPLE:
    if (display_mode)
      send_to_char(ch, "%s bonus: \tR%d\tn\r\n", attack_types[attack_type], str_bonus * 3 / 2);
    dambonus += str_bonus * 3 / 2;
    break;

  default:
    break;
  }

  if (HAS_FEAT(ch, FEAT_WEAPON_PROFICIENCY_KENDER) && wielded &&
      GET_OBJ_VAL(wielded, 0) == WEAPON_TYPE_HOOPAK)
  {
    if (display_mode)
      send_to_char(ch, "Kender Hoopak Prof: \tR2\tn\r\n");
    dambonus += 2;
  }

  if (display_mode)
    send_to_char(ch, "Size modifier: \tR%s%d\tn\r\n", size_modifiers[GET_SIZE(ch)] >= 0 ? "+" : "",
                 size_modifiers[GET_SIZE(ch)] * 2);
  dambonus += size_modifiers[GET_SIZE(ch)] * 2;

  /* Wilderness Warrior: Favored Enemy Mastery I - bonus damage vs favored enemies */
  if (vict && !IS_NPC(ch) && CLASS_LEVEL(ch, CLASS_RANGER) && attack_type != ATTACK_TYPE_RANGED)
  {
    if ((!IS_NPC(vict) && IS_FAV_ENEMY_OF(ch, RACE_TYPE_HUMANOID)) ||
        (IS_NPC(vict) && IS_FAV_ENEMY_OF(ch, GET_RACE(vict))))
    {
      int fe_mastery_bonus = get_ranger_favored_enemy_mastery_damage(ch);
      if (fe_mastery_bonus > 0)
      {
        dambonus += fe_mastery_bonus;
        if (display_mode)
          send_to_char(ch, "Favored Enemy Mastery I: \tR%d\tn\r\n", fe_mastery_bonus);
      }

      /* Wilderness Warrior: Deadly Hunter - +2d6 damage vs favored enemies */
      if (has_perk(ch, PERK_RANGER_DEADLY_HUNTER))
      {
        int deadly_hunter_bonus = dice(2, 6);
        dambonus += deadly_hunter_bonus;
        if (display_mode)
          send_to_char(ch, "Deadly Hunter: \tR%dd6\tn\r\n", 2);
      }
    }
  }

  // Sorcerer Draconic Bloodline Claw Attacks
  if (ch && vict && affected_by_spell(ch, SKILL_DRHRT_CLAWS) &&
      get_effective_draconic_bloodline_level(ch) >= 11)
  {
    if (display_mode)
      send_to_char(ch, "Draconic claw elemental damage bonus: \tR%d\tn\r\n",
                   add_draconic_claws_elemental_damage(ch, vict));
    dambonus += add_draconic_claws_elemental_damage(ch, vict);
  }

  /* penalties */

  /* Circumstance penalty */
  switch (GET_POS(ch))
  {
  case POS_SITTING:
  case POS_RESTING:
  case POS_SLEEPING:
  case POS_STUNNED:
  case POS_INCAP:
  case POS_MORTALLYW:
  case POS_DEAD:
    dambonus -= 2;
    if (display_mode)
      send_to_char(ch, "Position penalty: \tR-2\tn\r\n");
    break;
  case POS_FIGHTING:
  case POS_STANDING:
  default:
    break;
  }

  /* fatigued */
  if (AFF_FLAGGED(ch, AFF_FATIGUED))
  {
    if (display_mode)
      send_to_char(ch, "Fatigue penalty: \tR-2\tn\r\n");
    dambonus -= 2;
  }

  /* current implementation of intimidate */
  if (char_has_mud_event(ch, eINTIMIDATED))
  {
    if (display_mode)
      send_to_char(ch, "Intimidate penalty: \tR-6\tn\r\n");
    dambonus -= 6;
  }

  if (AFF_FLAGGED(ch, AFF_GRAPPLED) || AFF_FLAGGED(ch, AFF_ENTANGLED))
  {
    if (display_mode)
      send_to_char(ch, "Grapple/Entangle penalty: \tR-2\tn\r\n");
    dambonus -= 2;
  }

  if (IN_ROOM(ch) != NOWHERE && ROOM_AFFECTED(IN_ROOM(ch), RAFF_SOLID_FOG))
  {
    if (display_mode)
      send_to_char(ch, "Solid Fog penalty: \tR-2\tn\r\n");
    dambonus -= 2;
  }

  /* end penalties */

  if (IN_ROOM(ch) != NOWHERE && ROOM_AFFECTED(IN_ROOM(ch), RAFF_SACRED_SPACE) && IS_EVIL(ch))
  {
    dambonus -= 1;
    if (display_mode)
      send_to_char(ch, "Sacred Space Effect: \tR-1\tn\r\n");
  }

  /* weapon specialist */
  if (HAS_FEAT(ch, FEAT_WEAPON_SPECIALIZATION))
  {
    /* Check the weapon type, make sure it matches. */
    if (((wielded != NULL) &&
         HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_SPECIALIZATION),
                         weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily)) ||
        ((wielded == NULL) && HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_SPECIALIZATION),
                                              weapon_list[WEAPON_TYPE_UNARMED].weaponFamily)))
    {
      if (display_mode)
        send_to_char(ch, "Weapon specializiation: \tR2\tn\r\n");
      dambonus += 2;
    }
  }

  // double weapon focus
  if (HAS_FEAT(ch, FEAT_DOUBLE_WEAPON_SPECIALIZATION) && is_using_double_weapon(ch))
  {
    if (display_mode)
      send_to_char(ch, "DoubleWeapon specializiation: \tR2\tn\r\n");
    dambonus += 2;
  }

  if (!display_mode)
  {
    // Assassin stuff
    dambonus += GET_MARK_DAM_BONUS(ch);
    GET_MARK_DAM_BONUS(ch) = 0;
  }

  if (vict)
  {
    if (HAS_FEAT(ch, FEAT_ALIGNED_ATTACK_GOOD) && IS_GOOD(vict))
      dambonus += 2;
    else if (HAS_FEAT(ch, FEAT_ALIGNED_ATTACK_EVIL) && IS_EVIL(vict))
      dambonus += 2;
    else if (HAS_FEAT(ch, FEAT_ALIGNED_ATTACK_CHAOS) && IS_CHAOTIC(vict))
      dambonus += 2;
    else if (HAS_FEAT(ch, FEAT_ALIGNED_ATTACK_LAW) && IS_LAWFUL(vict))
      dambonus += 2;
  }

  if (HAS_FEAT(ch, FEAT_GREATER_WEAPON_SPECIALIZATION))
  {
    /* Check the weapon type, make sure it matches. */
    if (((wielded != NULL) &&
         HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_GREATER_WEAPON_SPECIALIZATION),
                         weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily)) ||
        ((wielded == NULL) && HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_GREATER_WEAPON_SPECIALIZATION),
                                              weapon_list[WEAPON_TYPE_UNARMED].weaponFamily)))
    {
      if (display_mode)
        send_to_char(ch, "Greater weapon specializiation: \tR4\tn\r\n");
      dambonus += 4;
    }
  }

  if (HAS_FEAT(ch, FEAT_EPIC_WEAPON_SPECIALIZATION))
  {
    /* Check the weapon type, make sure it matches. */
    if (((wielded != NULL) &&
         HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_EPIC_WEAPON_SPECIALIZATION),
                         weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily)) ||
        ((wielded == NULL) && HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_EPIC_WEAPON_SPECIALIZATION),
                                              weapon_list[WEAPON_TYPE_UNARMED].weaponFamily)))
    {
      if (display_mode)
        send_to_char(ch, "Greater weapon specializiation: \tR3\tn\r\n");
      dambonus += 3;
    }
  }

  /* weapon enhancement bonus */
  if (wielded)
  {
    // greater magic weapon
    if (affected_by_spell(ch, SPELL_GREATER_MAGIC_WEAPON))
    {
      if (display_mode)
        send_to_char(ch, "Weapon enhancement bonus: \tR%d\tn\r\n",
                     MAX(GET_ENHANCEMENT_BONUS(wielded),
                         get_char_affect_modifier(ch, SPELL_GREATER_MAGIC_WEAPON, APPLY_SPECIAL)));
      dambonus += MAX(GET_ENHANCEMENT_BONUS(wielded),
                      get_char_affect_modifier(ch, SPELL_GREATER_MAGIC_WEAPON, APPLY_SPECIAL));
    }
    else
    {
      if (display_mode)
        send_to_char(ch, "Weapon enhancement bonus: \tR%d\tn\r\n", GET_ENHANCEMENT_BONUS(wielded));
      dambonus += GET_ENHANCEMENT_BONUS(wielded);
    }
  }
  else if (affected_by_spell(ch, SPELL_GREATER_MAGIC_WEAPON))
  {
    if (display_mode)
      send_to_char(ch, "Unarmed enhancement bonus: \tR%d\tn\r\n",
                   get_char_affect_modifier(ch, SPELL_GREATER_MAGIC_WEAPON, APPLY_SPECIAL));
    dambonus += get_char_affect_modifier(ch, SPELL_GREATER_MAGIC_WEAPON, APPLY_SPECIAL);
  }

  /* Wilderness Warrior: Dual Strike I - off-hand weapon damage bonus */
  if ((attack_type == ATTACK_TYPE_OFFHAND || attack_type == ATTACK_TYPE_OFFHAND_SNEAK ||
             (attack_type == ATTACK_TYPE_RANGED && ch->char_specials.ranged_offhand)) &&
      is_dual_wielding(ch))
  {
    int dual_strike_bonus = get_ranger_dual_strike_offhand(ch);
    if (dual_strike_bonus > 0)
    {
      dambonus += dual_strike_bonus;
      if (display_mode)
        send_to_char(ch, "Dual Strike I: \tR%d\tn\r\n", dual_strike_bonus);
    }
  }

  /* Wilderness Warrior: Two-Weapon Focus II - damage bonus when dual wielding (both hands) */
  if (is_dual_wielding(ch))
  {
    int twf_damage_bonus = get_ranger_two_weapon_focus_damage(ch);
    if (twf_damage_bonus > 0)
    {
      dambonus += twf_damage_bonus;
      if (display_mode)
        send_to_char(ch, "Two-Weapon Focus II: \tR%d\tn\r\n", twf_damage_bonus);
    }

    /* Wilderness Warrior: Perfect WW Two-Weapon Fighting - additional damage when dual wielding */
    if (has_perk(ch, PERK_RANGER_PERFECT_WW_TWO_WEAPON_FIGHTING))
    {
      dambonus += 4;
      if (display_mode)
        send_to_char(ch, "Perfect WW Two-Weapon Fighting: \tR4\tn\r\n");
    }
  }

  /* monk glove enhancement bonus */
  if (MONK_TYPE(ch) && is_bare_handed(ch) && GET_EQ(ch, WEAR_HANDS) &&
      GET_OBJ_VAL(GET_EQ(ch, WEAR_HANDS), 0))
  {
    if (display_mode)
      send_to_char(ch, "Monk glove enhancement bonus: \tR%d\tn\r\n",
                   GET_OBJ_VAL(GET_EQ(ch, WEAR_HANDS), 0));
    dambonus += GET_OBJ_VAL(GET_EQ(ch, WEAR_HANDS), 0);
  }

  /* lich touch */
  if (is_bare_handed(ch) && IS_LICH(ch) && (!epic_destiny_undead_level(ch,DESTINY_LICH) || epic_destiny_undead_level(ch,DESTINY_LICH)>=2))
  {
    if (display_mode)
      send_to_char(ch, "Lich free hands bonus: \tR%d\tn\r\n", GET_LEVEL(ch) / 2);
    dambonus += GET_LEVEL(ch) / 2;
  }

  /* monk unarmed damage bonus from perks - applies to unarmed OR monk weapons */
  if (MONK_TYPE(ch) && (is_bare_handed(ch) || (wielded && is_monk_weapon(wielded))))
  {
    int monk_bonus = get_monk_unarmed_damage_bonus(ch);
    if (monk_bonus > 0)
    {
      if (display_mode)
        send_to_char(ch, "Monk unarmed damage bonus: \tR%d\tn\r\n", monk_bonus);
      dambonus += monk_bonus;
    }

    /* Legendary Fist bonus damage (2d6) */
    int legendary_damage = get_monk_legendary_fist_damage(ch);
    if (legendary_damage > 0)
    {
      if (display_mode)
        send_to_char(ch, "Legendary Fist bonus: \tR%d\tn\r\n", legendary_damage);
      dambonus += legendary_damage;
    }
  }

  /* Monk weapon damage bonus - One With Wood and Stone perk */
  if (wielded && !IS_NPC(ch))
  {
    int monk_weapon_bonus = get_monk_weapon_damage_bonus(ch, wielded);
    if (monk_weapon_bonus > 0)
    {
      if (display_mode)
        send_to_char(ch, "Monk weapon damage bonus: \tR%d\tn\r\n", monk_weapon_bonus);
      dambonus += monk_weapon_bonus;
    }
  }

  /* Druid wild shape damage bonus - Nature's Warrior perks */
  if (!IS_NPC(ch) && IS_WILDSHAPED(ch))
  {
    int druid_wildshape_bonus = get_druid_wild_shape_damage_bonus(ch);
    if (druid_wildshape_bonus > 0)
    {
      if (display_mode)
        send_to_char(ch, "Wild Shape Enhancement damage: \tR%d\tn\r\n", druid_wildshape_bonus);
      dambonus += druid_wildshape_bonus;
    }

    /* Elemental wild shape damage bonus */
    int druid_elemental_bonus = get_druid_elemental_damage_bonus(ch);
    if (druid_elemental_bonus > 0)
    {
      if (display_mode)
        send_to_char(ch, "Elemental Wild Shape damage: \tR%d\tn\r\n", druid_elemental_bonus);
      dambonus += druid_elemental_bonus;
    }
  }

  /* ranged includes arrow enhancement bonus + special ranged bonus to favored enemies with the epic favored enemy feat */
  if (ammo)
  {
    if (display_mode)
      send_to_char(ch, "Ammo enhancement bonus: \tR%d\tn\r\n", GET_ENHANCEMENT_BONUS(ammo));
    dambonus +=
        MAX(0, GET_ENHANCEMENT_BONUS(ammo) -
                   MAX(wielded ? GET_ENHANCEMENT_BONUS(wielded) : 0,
                       affected_by_spell(ch, SPELL_GREATER_MAGIC_WEAPON)
                           ? get_char_affect_modifier(ch, SPELL_GREATER_MAGIC_WEAPON, APPLY_SPECIAL)
                           : 0));

    if (GET_OBJ_VAL(ammo, 0) == AMMO_TYPE_ARROW &&
        HAS_FEAT(ch, FEAT_ENHANCE_ARROW_MAGIC) && display_mode)
      send_to_char(ch, "Enhance Arrow bonus (stacks with ammo): \tR%d\tn\r\n",
                   HAS_FEAT(ch, FEAT_ENHANCE_ARROW_MAGIC));
    if (GET_OBJ_VAL(ammo, 0) == AMMO_TYPE_ARROW)
      dambonus += HAS_FEAT(ch, FEAT_ENHANCE_ARROW_MAGIC);

    /* favored enemy */
    if (vict && vict != ch && !IS_NPC(ch) && CLASS_LEVEL(ch, CLASS_RANGER))
    {
      // checking if we have humanoid favored enemies for PC victims
      if (!IS_NPC(vict) && IS_FAV_ENEMY_OF(ch, RACE_TYPE_HUMANOID))
      {
        if (HAS_FEAT(ch, FEAT_EPIC_FAVORED_ENEMY))
        {
          if (display_mode)
            send_to_char(ch, "Epic favored enemy ranged dex bonus: \tR%d\tn\r\n",
                         GET_DEX_BONUS(ch));
          dambonus += GET_DEX_BONUS(ch);
        }
      }
      else if (IS_NPC(vict) && IS_FAV_ENEMY_OF(ch, GET_RACE(vict)))
      {
        if (HAS_FEAT(ch, FEAT_EPIC_FAVORED_ENEMY))
        {
          if (display_mode)
            send_to_char(ch, "Epic favored enemy ranged dex bonus: \tR%d\tn\r\n",
                         GET_DEX_BONUS(ch));
          dambonus += GET_DEX_BONUS(ch);
        }
      }
    }
  }

  /* wildshape bonus */
  if (IS_WILDSHAPED(ch) || IS_MORPHED(ch))
  {
    if (display_mode)
      send_to_char(ch, "Natural attack bonus: \tR%d\tn\r\n", HAS_FEAT(ch, FEAT_NATURAL_ATTACK));
    dambonus += HAS_FEAT(ch, FEAT_NATURAL_ATTACK);
  }

  /*
  if (wielded && GET_OBJ_MATERIAL(wielded) == MATERIAL_ADAMANTINE)
      dambonus++;
   */

  if (wielded && GET_OBJ_MATERIAL(wielded) == MATERIAL_DRAGONBONE)
    dambonus += 2;

  /* power attack */
  if (AFF_FLAGGED(ch, AFF_POWER_ATTACK) && attack_type != ATTACK_TYPE_RANGED)
  {
    int pa_bonus = COMBAT_MODE_VALUE(ch);

    /* Power Attack Training perk adds +2 damage */
    if (has_perk(ch, PERK_FIGHTER_POWER_ATTACK_TRAINING))
    {
      pa_bonus += 2;
    }

    /* Berserker Power Attack Mastery perks (Tier 1-3) */
    pa_bonus += get_berserker_power_attack_bonus(ch);
    pa_bonus += get_berserker_power_attack_mastery_3_bonus(ch);

    if (GET_EQ(ch, WEAR_WIELD_2H) && !is_using_double_weapon(ch))
    {
      dambonus += pa_bonus * 2; /* 2h weapons gets 2x bonus */
      if (display_mode)
        send_to_char(ch, "2h power attack bonus: \tR%d\tn\r\n", pa_bonus * 2);
    }
    else
    {
      dambonus += pa_bonus;
      if (display_mode)
        send_to_char(ch, "Power attack bonus: \tR%d\tn\r\n", pa_bonus);
    }
  }

  /* Berserker rage damage bonus */
  if (affected_by_spell(ch, SKILL_RAGE))
  {
    int rage_bonus = get_berserker_rage_damage_bonus(ch);
    int crimson_bonus = get_berserker_crimson_rage_bonus(ch);

    if (rage_bonus > 0)
    {
      dambonus += rage_bonus;
      if (display_mode)
        send_to_char(ch, "Rage damage bonus: \tR%d\tn\r\n", rage_bonus);
    }

    if (crimson_bonus > 0)
    {
      dambonus += crimson_bonus;
      if (display_mode)
        send_to_char(ch, "Crimson Rage bonus: \tR%d\tn\r\n", crimson_bonus);
    }
  }

  /* Paladin holy weapon damage bonus against evil */
  if (vict != NULL)
  {
    int holy_weapon_bonus = get_paladin_holy_weapon_damage_bonus(ch, vict);
    if (holy_weapon_bonus > 0)
    {
      dambonus += holy_weapon_bonus;
      if (display_mode)
        send_to_char(ch, "Holy Weapon (vs Evil): \tW%d\tn\r\n", holy_weapon_bonus);
    }

    /* Holy Sword +2d6 damage vs evil (requires Holy Blade active and Holy Sword perk) */
    if (affected_by_spell(ch, SKILL_HOLY_BLADE) && has_paladin_holy_sword(ch) && IS_EVIL(vict))
    {
      int holy_sword_dice = dice(2, 6);
      dambonus += holy_sword_dice;
      if (display_mode)
        send_to_char(ch, "Holy Sword (vs Evil): \tW%d\tn\r\n", holy_sword_dice);
    }

    /* Inquisitor Enhanced Bane - bonus damage against judgment target */
    if (!IS_NPC(ch) && HAS_REAL_FEAT(ch, FEAT_JUDGEMENT))
    {
      int bane_damage = 0;
      bool applies = false;

      /* Check if target matches judgment target directly */
      if (GET_JUDGEMENT_TARGET(ch) && vict == GET_JUDGEMENT_TARGET(ch))
      {
        applies = true;
      }
      /* Check rank 4 - AoE effect on all creatures of same type as judgment target */
      else if (GET_JUDGEMENT_TARGET(ch) && has_inquisitor_enhanced_bane_aoe(ch))
      {
        /* Compare race for NPCs, or use RACE_TYPE_HUMANOID for PCs */
        if ((!IS_NPC(vict) && !IS_NPC(GET_JUDGEMENT_TARGET(ch))) ||
            (IS_NPC(vict) && IS_NPC(GET_JUDGEMENT_TARGET(ch)) &&
             GET_RACE(vict) == GET_RACE(GET_JUDGEMENT_TARGET(ch))))
        {
          applies = true;
        }
      }

      if (applies)
      {
        bane_damage = get_inquisitor_enhanced_bane_damage(ch);
        if (bane_damage > 0)
        {
          dambonus += bane_damage;
          if (display_mode)
            send_to_char(ch, "Enhanced Bane: \tY%d\tn\r\n", bane_damage);
        }
      }
    }
  }

  if (HAS_FEAT(ch, FEAT_BG_GLADIATOR) && GET_CLAN(ch) > 0 &&
      are_clans_allied(GET_CLAN(ch), zone_table[world[IN_ROOM(ch)].zone].faction))
  {
    if (display_mode)
      send_to_char(ch, "Gladiator in Allied Area: \tR+1\tn\r\n");
    dambonus += 1;
  }

  if (HAS_FEAT(ch, FEAT_BG_SAILOR) && IN_WATER(ch))
  {
    if (display_mode)
      send_to_char(ch, "Sailor In/Near Water: \tR+1\tn\r\n");
    dambonus += 1;
  }

  if (has_sage_mob_bonus(ch))
  {
    if (display_mode)
      send_to_char(ch, "Sage Mob Research Bonus: \tR+1\tn\r\n");
    dambonus += 1;
  }

  if (!IS_NPC(ch) && affected_by_spell(ch, AFFECT_INQUISITOR_DEADLY_AIM))
  {
    int deadly_aim_bonus = get_inquisitor_deadly_aim_damage_bonus(ch);
    if (deadly_aim_bonus > 0)
    {
      dambonus += deadly_aim_bonus;
      if (display_mode)
        send_to_char(ch, "Deadly Aim (Inquisitor): \tR%d\tn\r\n", deadly_aim_bonus);
    }
  }
  else if (AFF_FLAGGED(ch, AFF_DEADLY_AIM) && attack_type == ATTACK_TYPE_RANGED)
  {
    dambonus += deadly_aim_step(ch) * 2;
    if (display_mode)
      send_to_char(ch, "deadly aim bonus: \tR%d\tn\r\n", deadly_aim_step(ch) * 2);
  }

  if (HAS_FEAT(ch, FEAT_BG_HERMIT) && get_party_size_same_room(ch))
  {
    if (display_mode)
      send_to_char(ch, "Hermit Fighting Solo: \tR+1\tn\r\n");
    dambonus += 1;
  }

  /* crystal fist */
  if (affected_by_spell(ch, RACIAL_ABILITY_CRYSTAL_FIST))
  {
    dambonus += 3;
    if (display_mode)
      send_to_char(ch, "Crystal fist bonus: \tR3\tn\r\n");
  }

  /* insectbeing trelux */
  if (affected_by_spell(ch, RACIAL_ABILITY_INSECTBEING))
  {
    dambonus += GET_LEVEL(ch) / 6;
    if (display_mode)
      send_to_char(ch, "Insect-Being bonus: \tR%d\tn\r\n", GET_LEVEL(ch) / 6);
  }

  /* smite evil (remove after one attack) */
  if (affected_by_spell(ch, SKILL_SMITE_EVIL) && vict)
  {
    if (display_mode)
      send_to_char(ch, "Smite Evil bonus: \tR%d\tn\r\n",
                   get_smite_evil_level(ch) * smite_evil_target_type(vict));
    dambonus += get_smite_evil_level(ch) * smite_evil_target_type(vict);

    /* Improved Smite perk - add bonus dice damage */
    if (!IS_NPC(ch))
    {
      int cleric_smite_dice = get_cleric_smite_evil_dice(ch);
      int improved_smite_dice = get_paladin_improved_smite_dice(ch);

      if (cleric_smite_dice > 0 && IS_EVIL(vict))
      {
        int cleric_smite_dam = dice(cleric_smite_dice, 6);
        dambonus += cleric_smite_dam;
        if (display_mode)
          send_to_char(ch, "Cleric Smite Evil: \tR%dd6 (%d)\tn\r\n", cleric_smite_dice,
                       cleric_smite_dam);
      }

      if (improved_smite_dice > 0 && smite_evil_target_type(vict))
      {
        int bonus_dam = dice(improved_smite_dice, 6);
        dambonus += bonus_dam;
        if (display_mode)
          send_to_char(ch, "Improved Smite: \tR%dd6 (%d)\tn\r\n", improved_smite_dice, bonus_dam);
      }

      /* Exorcism of the Slain - extra damage vs outsiders/demons/devils */
      /* TODO: Add proper subrace checks when demon/devil/outsider subraces are defined */
      if (has_paladin_exorcism_of_the_slain(ch) && IS_EVIL(vict))
      {
        int exorcism_dam = dice(4, 6);
        dambonus += exorcism_dam;
        if (display_mode)
          send_to_char(ch, "Exorcism of the Slain: \tR4d6 (%d)\tn\r\n", exorcism_dam);
      }
    }
  }
  /* smite good (remove after one attack) */
  if (affected_by_spell(ch, SKILL_SMITE_GOOD) && vict)
  {
    if (display_mode)
      send_to_char(ch, "Smite Good bonus: \tR%d\tn\r\n",
                   get_smite_good_level(ch) * smite_good_target_type(vict));

    dambonus += get_smite_good_level(ch) * smite_good_target_type(vict);

    /* Blackguard: Dark Channel - extra 1d6 damage and bypass DR/good */
    if (!IS_NPC(ch))
    {
      int dc_bonus = get_blackguard_dark_channel_damage(ch);
      if (dc_bonus > 0 && smite_good_target_type(vict))
      {
        dambonus += dc_bonus;
        if (display_mode)
          send_to_char(ch, "Dark Channel: \tR1d6 (%d)\tn\r\n", dc_bonus);
      }
    }
  }
  /* destructive smite (remove after one attack) */
  if (affected_by_spell(ch, SKILL_SMITE_DESTRUCTION) && vict)
  {
    if (display_mode)
      send_to_char(ch, "Destructive Smite bonus: \tR%d\tn\r\n", (DIVINE_LEVEL(ch) / 2) + 1);
    dambonus += (DIVINE_LEVEL(ch) / 2) + 1;
    if (mode == MODE_NORMAL_HIT && !display_mode)
      affect_from_char(ch, SKILL_SMITE_DESTRUCTION);
  }

  // vampire bonuses / penalties for feeding
  dambonus += vampire_last_feeding_adjustment(ch);

  /* favored enemy */
  if (vict && vict != ch && !IS_NPC(ch) && CLASS_LEVEL(ch, CLASS_RANGER))
  {
    // checking if we have humanoid favored enemies for PC victims
    if (!IS_NPC(vict) && IS_FAV_ENEMY_OF(ch, RACE_TYPE_HUMANOID))
    {
      if (display_mode)
        send_to_char(ch, "Favored enemy bonus: \tR%d\tn\r\n",
                     CLASS_LEVEL(ch, CLASS_RANGER) / 5 + 2);
      dambonus += CLASS_LEVEL(ch, CLASS_RANGER) / 3 + 2;

      if (HAS_FEAT(ch, FEAT_EPIC_FAVORED_ENEMY))
      {
        if (display_mode)
          send_to_char(ch, "Epic favored enemy bonus: \tR4\tn\r\n");
        dambonus += 6;
      }
    }
    else if (IS_NPC(vict) && IS_FAV_ENEMY_OF(ch, GET_RACE(vict)))
    {
      if (display_mode)
        send_to_char(ch, "Favored enemy bonus: \tR%d\tn\r\n",
                     CLASS_LEVEL(ch, CLASS_RANGER) / 5 + 2);
      dambonus += CLASS_LEVEL(ch, CLASS_RANGER) / 3 + 2;

      if (HAS_FEAT(ch, FEAT_EPIC_FAVORED_ENEMY))
      {
        if (display_mode)
          send_to_char(ch, "Epic favored enemy bonus: \tR4\tn\r\n");
        dambonus += 6;
      }
    }
  }

  /* paladin's divine bond */
  /* maximum of 6 damage 1 + level / 3 (past level 5) */
  if (HAS_FEAT(ch, FEAT_DIVINE_BOND))
  {
    if (display_mode)
      send_to_char(ch, "Divine bond bonus: \tR%d\tn\r\n",
                   MIN(6, 1 + MAX(0, (CLASS_LEVEL(ch, CLASS_PALADIN) - 5) / 3)));
    dambonus += MIN(6, 1 + MAX(0, (CLASS_LEVEL(ch, CLASS_PALADIN) - 5) / 3));
  }

  /* morale bonus */
  if (affected_by_spell(ch, SKILL_POWERFUL_BLOW))
  {
    if (display_mode)
      send_to_char(ch, "Powerful blow bonus: \tR%d\tn\r\n", CLASS_LEVEL(ch, CLASS_BERSERKER));
    dambonus += CLASS_LEVEL(ch, CLASS_BERSERKER);
  } /* THIS IS JUST FOR SHOW, it gets taken out before the damage is calculated
     * the actual damage bonus is inserted in the damage code */

  /* if the victim is using 'come and get me' then they will be vulnerable */
  if (vict && affected_by_spell(vict, SKILL_COME_AND_GET_ME))
  {
    if (display_mode)
      send_to_char(ch, "Opponent has 'come and get me' bonus: \tR4\tn\r\n");
    dambonus += 4;
  }

  /* temporary filler for ki-strike until we get it working right */
  if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_KI_STRIKE))
  {
    if (display_mode)
      send_to_char(ch, "Ki Strike bonus: \tR%d\tn\r\n", HAS_FEAT(ch, FEAT_KI_STRIKE));
    dambonus += HAS_FEAT(ch, FEAT_KI_STRIKE);
  }

  /* precise strike mechanic for duelist */
  if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_PRECISE_STRIKE) && HAS_FREE_HAND(ch) &&
      compute_gear_armor_type(ch) <= ARMOR_TYPE_LIGHT)
  {
    if (display_mode)
      send_to_char(ch, "Precise Strike bonus: \tR%d\tn\r\n",
                   MAX(1, CLASS_LEVEL(ch, CLASS_DUELIST)));
  }
  if (vict && !IS_NPC(ch) && HAS_FEAT(ch, FEAT_PRECISE_STRIKE) &&
      HAS_FREE_HAND(ch) && compute_gear_armor_type(ch) <= ARMOR_TYPE_LIGHT)
  {
    /* Share this immunity result with Find the Seam: fortification can be probabilistic. */
    if (!IS_IMMUNE_CRITS(ch, vict))
      dambonus += MAX(1, CLASS_LEVEL(ch, CLASS_DUELIST));
    else if (!display_mode)
      CI_STATE(ch).precision_blocked = TRUE;
  }

  if (HAS_FEAT(ch, FEAT_MASTER_OF_THE_MIND))
  {
    dambonus +=
        MIN((affected_by_spell(ch, PSIONIC_ABILITY_PSIONIC_FOCUS) ? 10 : 5), GET_INT_BONUS(ch));
    if (display_mode)
      send_to_char(
          ch, "Master of the Mind bonus: \tR%d\tn\r\n",
          MIN((affected_by_spell(ch, PSIONIC_ABILITY_PSIONIC_FOCUS) ? 10 : 5), GET_INT_BONUS(ch)));
  }

  /* light blindness - dayblind, underdark/underworld penalties */
  if (IN_ROOM(ch)!=NOWHERE && IS_DAYLIT(IN_ROOM(ch)) && ((!IS_NPC(ch) && HAS_FEAT(ch, FEAT_LIGHT_BLINDNESS)) || (IS_NPC(ch) && ch->monster_light_blindness)))
  {
    dambonus -= 1;
    if (display_mode)
      send_to_char(ch, "Dayblind penalty: \tR-1\tn\r\n");
  }

  /* trelux pincers bonus */
  if (GET_RACE(ch) == RACE_TRELUX)
  {
    dambonus += GET_LEVEL(ch) / 5;
  }

  /* Warrior weapon damage perks apply to ranged weapons too. */
  if (!IS_NPC(ch))
  {
    int perk_bonus = attack_type == ATTACK_TYPE_RANGED
                         ? get_warrior_weapon_bonus(ch, PERK_EFFECT_WEAPON_DAMAGE)
                         : get_perk_weapon_damage_bonus(ch, wielded, vict);
    if (perk_bonus != 0)
    {
      dambonus += perk_bonus;
      if (display_mode)
        send_to_char(ch, "Perk Weapon Damage bonus: \tR%d\tn\r\n", perk_bonus);
    }
  }

  /* Blackguard: Cruel Edge bonus damage vs fearful foes */
  if (!IS_NPC(ch) && vict && (AFF_FLAGGED(vict, AFF_FEAR) || AFF_FLAGGED(vict, AFF_SHAKEN)))
  {
    int cruel_bonus = get_blackguard_cruel_edge_damage_bonus(ch, vict);
    if (cruel_bonus > 0)
    {
      dambonus += cruel_bonus;
      if (display_mode)
        send_to_char(ch, "Cruel Edge bonus: \tR%d\tn\r\n", cruel_bonus);
    }
  }

  /* Add ranger ranged perk bonuses - only for ranged attacks */
  if (!IS_NPC(ch) && attack_type == ATTACK_TYPE_RANGED)
  {
    int ranger_ranged_bonus = get_ranger_ranged_damage_bonus(ch, wielded);
    if (ranger_ranged_bonus != 0)
    {
      dambonus += ranger_ranged_bonus;
      if (display_mode)
        send_to_char(ch, "Ranger Ranged Damage bonus: \tR%d\tn\r\n", ranger_ranged_bonus);
    }
  }

  if (mode != MODE_NORMAL_HIT)
  {
    int force = legendary_foundation_weapon(ch, wielded, true);
    dambonus += force;
    if (force)
      send_to_char(ch, "Legendary Force: +%d (flat, not critical-multiplied)\r\n", force);
  }

  /****************************************/
  /**** display, keep mods above this *****/
  /****************************************/
  if (display_mode)
  {
    send_to_char(ch, "\tYTotal Damage Bonus:  \tR**%d**\tn\r\n\r\n", dambonus);
  }
  else if (mode != MODE_NORMAL_HIT)
  {
    send_to_char(ch, "Dam Bonus:  %d\r\n\r\n", dambonus);
  }

  return (MIN(MAX_DAM_BONUS, dambonus));
}

/* when unarmed, this is how we handle weapon dice */
void compute_barehand_dam_dice(struct char_data *ch, int *diceOne, int *diceTwo)
{
  if (!ch)
    return;

  int monkLevel = MONK_TYPE(ch);

  if (IS_NPC(ch))
  {
    *diceOne = ch->mob_specials.damnodice;
    *diceTwo = ch->mob_specials.damsizedice;
  }
  else
  {
    if (monkLevel)
    { // monk?
      if (monkLevel < 3)
      {
        *diceOne = 1;
        *diceTwo = 6;
      }
      else if (monkLevel < 6)
      {
        *diceOne = 1;
        *diceTwo = 8;
      }
      else if (monkLevel < 9)
      {
        *diceOne = 1;
        *diceTwo = 10;
      }
      else if (monkLevel < 12)
      {
        *diceOne = 2;
        *diceTwo = 6;
      }
      else if (monkLevel < 15)
      {
        *diceOne = 4;
        *diceTwo = 4;
      }
      else if (monkLevel < 18)
      {
        *diceOne = 4;
        *diceTwo = 5;
      }
      else if (monkLevel < 21)
      {
        *diceOne = 4;
        *diceTwo = 6;
      }
      else if (monkLevel < 24)
      {
        *diceOne = 5;
        *diceTwo = 6;
      }
      else if (monkLevel < 27)
      {
        *diceOne = 6;
        *diceTwo = 6;
      }
      else
      {
        *diceOne = 7;
        *diceTwo = 7;
      }
      if (GET_RACE(ch) == RACE_TRELUX)
      {
        /* at level 20 they get an extra die/roll */
        *diceOne = *diceOne + 1 + (GET_LEVEL(ch) / 20);
        *diceTwo = *diceTwo + 1 + (GET_LEVEL(ch) / 20);
      }
      if (IS_LICH(ch) && !epic_destiny_undead_level(ch,DESTINY_LICH))
      {
        *diceOne = *diceOne + 1;
      }
    }

    // non-monk bare-hand damage

    else
    {
      if (GET_RACE(ch) == RACE_TRELUX)
      {
        if (affected_by_spell(ch, PSIONIC_OAK_BODY) || affected_by_spell(ch, PSIONIC_BODY_OF_IRON))
        {
          *diceOne = 3 + (GET_LEVEL(ch) / 20);
          *diceTwo = 6 + (GET_LEVEL(ch) / 20);
        }
        else
        {
          *diceOne = 2 + (GET_LEVEL(ch) / 20);
          *diceTwo = 6 + (GET_LEVEL(ch) / 20);
        }
      }

      else if (IS_LICH(ch) && !epic_destiny_undead_level(ch,DESTINY_LICH))
      {
        if (affected_by_spell(ch, PSIONIC_OAK_BODY) || affected_by_spell(ch, PSIONIC_BODY_OF_IRON))
        {
          *diceOne = 3;
          *diceTwo = 4;
        }
        else
        {
          *diceOne = 2;
          *diceTwo = 4;
        }
      }

      else
      {
        if (affected_by_spell(ch, PSIONIC_OAK_BODY) || affected_by_spell(ch, PSIONIC_BODY_OF_IRON))
        {
          *diceOne = 1;
          *diceTwo = 6;
        }
        else
        {
          *diceOne = 1;
          *diceTwo = 2;
        }
      }
    }
  }
  if(epic_destiny_undead_level(ch,DESTINY_LICH)>=2 && (*diceOne)*((*diceTwo)+1)<10) { *diceOne=2;*diceTwo=4; }

}

/* TODO! */

/*
int crit_range_extension(struct char_data *ch, struct obj_data *weap) {
  int ext = weap ? GET_OBJ_VAL(weap, VAL_WEAPON_CRITRANGE) + 1 : 1; // include 20
  int tp = weap ? GET_OBJ_VAL(weap, VAL_WEAPON_SKILL) : WEAPON_TYPE_UNARMED;
  int mult = 1;
  int imp_crit = FALSE;

  if (HAS_COMBAT_FEAT(ch, CFEAT_IMPROVED_CRITICAL, tp) ||
      has_weapon_feat(ch, FEAT_IMPROVED_CRITICAL, tp))
    imp_crit = TRUE;

  if (AFF_FLAGGED(ch, AFF_KEEN_WEAPON)) {
    if (weap) {
      if (IS_SET(weapon_list[GET_OBJ_VAL(weap, 0)].damageTypes, DAMAGE_TYPE_SLASHING))
        imp_crit = TRUE;
      else if (IS_SET(weapon_list[GET_OBJ_VAL(weap, 0)].damageTypes, DAMAGE_TYPE_PIERCING))
        imp_crit = TRUE;
    } else if (IS_NPC(ch)) {
      switch (GET_ATTACK(ch) + TYPE_HIT) {
        case TYPE_SLASH:
        case TYPE_BITE:
        case TYPE_SHOOT:
        case TYPE_CLEAVE:
        case TYPE_CLAW:
        case TYPE_LASH:
        case TYPE_THRASH:
        case TYPE_PIERCE:
        case TYPE_GORE:
          imp_crit = TRUE;
          break;
      }
    } else {
      if (HAS_FEAT(ch, FEAT_CLAWS_AND_BITE))
        imp_crit = TRUE;
    }
  }

  if (AFF_FLAGGED(ch, AFF_IMPACT_WEAPON)) {
    if (weap) {
      if (IS_SET(weapon_list[GET_OBJ_VAL(weap, 0)].damageTypes, DAMAGE_TYPE_BLUDGEONING))
        imp_crit = TRUE;
    } else if (IS_NPC(ch)) {
      switch (GET_ATTACK(ch) + TYPE_HIT) {
        case TYPE_HIT:
        case TYPE_STUN:
        case TYPE_BLUDGEON:
        case TYPE_BLAST:
        case TYPE_PUNCH:
        case TYPE_BATTER:
          imp_crit = TRUE;
          break;
      }
    } else {
      if (!HAS_FEAT(ch, FEAT_CLAWS_AND_BITE))
        imp_crit = TRUE;
    }
  }

  if (imp_crit)
    mult++;
  if (HAS_WEAPON_MASTERY(ch, weap) && HAS_FEAT(ch, FEAT_KI_CRITICAL))
    mult++;

  return (ext * mult) - 1; // difference from 20
}
 */

int determine_threat_range(struct char_data *ch, struct obj_data *wielded, struct char_data *victim)
{
  struct obj_data melee_profile;
  empty_launcher_melee_profile(ch, &wielded, &melee_profile, ATTACK_TYPE_PRIMARY);

  int threat_range = 19;

  if (wielded)
    threat_range = 20 - weapon_list[GET_OBJ_VAL(wielded, 0)].critRange;
  else
  {
    threat_range = 20;
  }

  /* mods */
  if (HAS_FEAT(ch, FEAT_IMPROVED_CRITICAL) || is_using_keen_weapon(ch))
  { /* Check the weapon type, make sure it matches. */
    if ((((wielded != NULL) &&
          HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_IMPROVED_CRITICAL),
                          weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily)) ||
         ((wielded == NULL) && HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_IMPROVED_CRITICAL),
                                               weapon_list[WEAPON_TYPE_UNARMED].weaponFamily))) ||
        is_using_keen_weapon(ch))
    {
      if ((wielded == NULL) || weapon_list[GET_OBJ_VAL(wielded, 0)].critRange == 0)
      {
        threat_range--;
      }
      else
      {
        /* Subtract the threat range again, with +1 to correspond to 20.
         * i.e. a 20-only weapon (range 0) will be reduced by (0+1) so that the result is 19-20.
         *      a 19-20 weapon (range 1) will be reduced by (1+1) so that the result is 17-20.
         *      a 18-20 weapon (range 2) will be reduced by (2+1) so that the result is 15-20.
         */
        threat_range -= (weapon_list[GET_OBJ_VAL(wielded, 0)].critRange + 1);
      }
    }
  }

  if (HAS_FEAT(ch, FEAT_CRITICAL_SPECIALIST))
  { /* Check the weapon type, make sure it matches. */
    if (((wielded != NULL) &&
         HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_FOCUS),
                         weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily)) ||
        ((wielded == NULL) && HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_FOCUS),
                                              weapon_list[WEAPON_TYPE_UNARMED].weaponFamily)))
      threat_range -= HAS_FEAT(ch, FEAT_CRITICAL_SPECIALIST);
  }

  if (HAS_FEAT(ch, FEAT_KEEN_STRIKE) && is_bare_handed(ch))
  {
    threat_range -= 2;
  }

  if (HAS_FEAT(ch, FEAT_TONGUE_OF_THE_SUN_AND_MOON) && is_bare_handed(ch))
  {
    threat_range--;
  }

  if (affected_by_spell(ch, PSIONIC_ABILITY_PSIONIC_FOCUS) && HAS_FEAT(ch, FEAT_CRITICAL_FOCUS))
    threat_range--;

  // double weapon focus
  if (HAS_FEAT(ch, FEAT_DOUBLE_WEAPON_CRITICAL) && is_using_double_weapon(ch))
    threat_range--;

  /* Improved Critical Threat perk */
  if (has_perk(ch, PERK_FIGHTER_IMPROVED_CRITICAL_THREAT))
    threat_range--;

  /* Berserker Improved Critical I */
  if (!IS_NPC(ch))
  {
    int berserker_crit_bonus = get_berserker_critical_bonus(ch);
    if (berserker_crit_bonus > 0)
      threat_range -= berserker_crit_bonus;
  }

  /* Master Assassin crit range bonus */
  if (!IS_NPC(ch))
  {
    int assassin_bonus = get_master_assassin_crit_bonus(ch);
    if (assassin_bonus > 0)
      threat_range -= assassin_bonus;
  }

  /* Monk unarmed crit range bonus - applies to unarmed attacks only */
  if (MONK_TYPE(ch) && (is_bare_handed(ch)))
  {
    int monk_crit_range = get_monk_unarmed_crit_range(ch);
    if (monk_crit_range < 20)
      threat_range = MIN(threat_range, monk_crit_range);
  }

  /* Druid Natural Weapons II - improved crit range for wild shape natural weapons */
  if (!IS_NPC(ch) && IS_WILDSHAPED(ch) && !wielded && has_druid_natural_weapons_improved_crit(ch))
  {
    threat_range = MIN(threat_range, 19);
  }

  /* Ranger: Improved Critical: Ranged I - applies only to ranged weapons */
  if (!IS_NPC(ch) && wielded)
  {
    int weapon_type = GET_OBJ_VAL(wielded, 0);
    bool is_ranged_weapon = IS_SET(weapon_list[weapon_type].weaponFlags, WEAPON_FLAG_RANGED);
    if (is_ranged_weapon && has_perk(ch, PERK_RANGER_IMPROVED_CRITICAL_RANGED_I))
    {
      threat_range--;
    }
    /* Ranger: Master Archer - crit range becomes 19-20 for ranged */
    if (is_ranged_weapon && has_perk(ch, PERK_RANGER_MASTER_ARCHER))
    {
      threat_range = MIN(threat_range, 19);
    }
  }

  /* Bard Swashbuckler: Duelist's Poise - +1 threat range with finesse weapon */
  if (!IS_NPC(ch))
  {
    int poise_bonus = get_bard_duelists_poise_threat_range_bonus(ch);
    if (poise_bonus > 0)
      threat_range -= poise_bonus;
  }

  /* Wilderness Warrior: Apex Predator - improved crit range vs favored enemies */
  if (!IS_NPC(ch) && victim && has_perk(ch, PERK_RANGER_APEX_PREDATOR))
  {
    if ((!IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, RACE_TYPE_HUMANOID)) ||
        (IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, GET_RACE(victim))))
    {
      threat_range--;
    }
  }

  /* Blackguard: Blackened Precision - while Profane Weapon Bond active, improve threat range */
  if (!IS_NPC(ch) && has_blackguard_blackened_precision(ch) &&
      affected_by_spell(ch, AFFECT_BLACKGUARD_PROFANE_WEAPON_BOND))
  {
    threat_range--;
  }

  /* end mods */

  if (threat_range <= 2) /* just in case */
    threat_range = 3;
  return threat_range;
}

#define CRIT_MULTI_MIN 2
#define CRIT_MULTI_MAX 7

int determine_critical_multiplier(struct char_data *ch, struct obj_data *wielded,
                                  struct char_data *victim)
{
  struct obj_data melee_profile;
  empty_launcher_melee_profile(ch, &wielded, &melee_profile, ATTACK_TYPE_PRIMARY);

  int crit_multi = 2;

  if (wielded)
  {
    switch (weapon_list[GET_OBJ_VAL(wielded, 0)].critMult)
    {
    case CRIT_X2:
      crit_multi = 2;
      break;
    case CRIT_X3:
      crit_multi = 3;
      break;
    case CRIT_X4:
      crit_multi = 4;
      break;
    case CRIT_X5:
      crit_multi = 5;
      break;
    case CRIT_X6:
      crit_multi = 6;
      break;
    }
  }

  if (HAS_FEAT(ch, FEAT_INCREASED_MULTIPLIER))
  { /* Check the weapon type, make sure it matches. */
    if (((wielded != NULL) &&
         HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_FOCUS),
                         weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily)) ||
        ((wielded == NULL) && HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_FOCUS),
                                              weapon_list[WEAPON_TYPE_UNARMED].weaponFamily)))
      crit_multi += HAS_FEAT(ch, FEAT_INCREASED_MULTIPLIER);
  }

  /* Legendary Fist: unarmed attacks get x3 multiplier */
  if (is_bare_handed(ch) && has_monk_legendary_fist(ch))
  {
    crit_multi = MAX(crit_multi, 3);
  }

  /* Natural Fury druid perk: critical hits deal triple damage while wild shaped */
  if (!IS_NPC(ch) && IS_WILDSHAPED(ch) && has_druid_natural_fury(ch))
  {
    crit_multi = MAX(crit_multi, 3);
  }

  /* Ranger: Master Archer - ranged crit multiplier becomes x4 */
  if (!IS_NPC(ch) && wielded)
  {
    int weapon_type = GET_OBJ_VAL(wielded, 0);
    if (IS_SET(weapon_list[weapon_type].weaponFlags, WEAPON_FLAG_RANGED) &&
        has_perk(ch, PERK_RANGER_MASTER_ARCHER))
    {
      crit_multi = MAX(crit_multi, 4);
    }
  }

  /* high level mobs are getting a crit bonus here */
  if (IS_NPC(ch) && GET_LEVEL(ch) > 30)
  {
    crit_multi += (GET_LEVEL(ch) - 30);
  }

  /* Wilderness Warrior: Apex Predator - improved crit multiplier vs favored enemies */
  if (!IS_NPC(ch) && victim && has_perk(ch, PERK_RANGER_APEX_PREDATOR))
  {
    if ((!IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, RACE_TYPE_HUMANOID)) ||
        (IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, GET_RACE(victim))))
    {
      crit_multi++;
    }
  }

  /* Blackguard: Blackened Precision - while Profane Weapon Bond active, improve crit multiplier */
  if (!IS_NPC(ch) && has_blackguard_blackened_precision(ch) &&
      affected_by_spell(ch, AFFECT_BLACKGUARD_PROFANE_WEAPON_BOND))
  {
    crit_multi++;
  }

  if (!IS_NPC(ch) && affected_by_spell(ch, AFFECT_BERSERKER_FRENZY))
  {
    crit_multi += 2;
  }

  /* establish some caps */
  if (crit_multi < CRIT_MULTI_MIN)
    crit_multi = CRIT_MULTI_MIN;
  if (crit_multi > CRIT_MULTI_MAX)
    crit_multi = CRIT_MULTI_MAX;

  return crit_multi;
}
#undef CRIT_MULTI_MIN
#undef CRIT_MULTI_MAX

/* computes damage dice based on bare-hands, weapon, class (monk), or
 npc's (which use special bare hand damage dice) */

/* #define MODE_NORMAL_HIT       0
   #define MODE_DISPLAY_PRIMARY  2
   #define MODE_DISPLAY_OFFHAND  3
   #define MODE_DISPLAY_RANGED   4 */
int compute_dam_dice(struct char_data *ch, struct char_data *victim, struct obj_data *wielded,
                     int mode, int attack_type)
{
  struct obj_data melee_profile;
  empty_launcher_melee_profile(ch, &wielded, &melee_profile, attack_type);

  int diceOne = 0, diceTwo = 0;
  bool is_ranged = FALSE;

  /* going to check if we are in a state ready to use ranged weapon
     before anything else */
  if (ranged_ammunition(ch) != NULL)
  {
    is_ranged = TRUE;
    /* this -has- to be a weapon, can_fire_ammo() already verified this */
    wielded = get_wielded(ch, ATTACK_TYPE_RANGED);
  } /* should be ready to check for ranged */

  // just information mode
  if (mode == MODE_DISPLAY_PRIMARY)
  {
    if (IS_WILDSHAPED(ch) || IS_MORPHED(ch))
    {
      if (IS_PIXIE(ch))
        send_to_char(ch, "A Tiny Short Sword\r\n");
      if (IS_EFREETI(ch))
        send_to_char(ch, "A Flaming Ranseur\r\n");
      else if (IS_IRON_GOLEM(ch))
        send_to_char(ch, "Huge Iron Fists\r\n");
      else
        send_to_char(ch, "Claws, Teeth and Smash!\r\n");
    }
    else if (affected_by_spell(ch, SKILL_DRHRT_CLAWS))
    {
      send_to_char(ch, "Draconic Claws!\r\n");
    }
    else if (!GET_EQ(ch, WEAR_WIELD_1) && !GET_EQ(ch, WEAR_WIELD_2H))
    {
      send_to_char(ch, "Bare-hands\r\n");
    }
    else
    {
      if (GET_EQ(ch, WEAR_WIELD_2H))
        wielded = GET_EQ(ch, WEAR_WIELD_2H);
      else
        wielded = GET_EQ(ch, WEAR_WIELD_1);
      show_obj_to_char(wielded, ch, SHOW_OBJ_SHORT, 0);
    }
  }
  else if (mode == MODE_DISPLAY_OFFHAND)
  {
    if (is_using_double_weapon(ch))
    {
      show_obj_to_char(GET_EQ(ch, WEAR_WIELD_2H), ch, SHOW_OBJ_SHORT, 0);
    }
    else if (!GET_EQ(ch, WEAR_WIELD_OFFHAND))
    {
      send_to_char(ch, "Bare-hands\r\n");
    }
    else
    {
      wielded = GET_EQ(ch, WEAR_WIELD_OFFHAND);
      show_obj_to_char(GET_EQ(ch, WEAR_WIELD_OFFHAND), ch, SHOW_OBJ_SHORT, 0);
    }
  }
  else if (mode == MODE_DISPLAY_RANGED && is_ranged)
  { // ranged info
    show_obj_to_char(wielded, ch, SHOW_OBJ_SHORT, 0);
  }

  /* real calculations */
  if (IS_WILDSHAPED(ch))
  {
    diceOne = MAX(1, HAS_FEAT(ch, FEAT_NATURAL_ATTACK));
    switch (GET_SIZE(ch))
    {
    case SIZE_FINE:
      diceTwo = 1;
      break;
    case SIZE_DIMINUTIVE:
      diceTwo = 1;
      break;
    case SIZE_TINY:
      diceTwo = 2;
      break;
    case SIZE_SMALL:
      diceTwo = 3;
      break;
    case SIZE_MEDIUM:
      diceTwo = 4;
      break;
    case SIZE_LARGE:
      diceTwo = 4;
      break;
    case SIZE_HUGE:
      diceTwo = 5;
      break;
    case SIZE_GARGANTUAN:
      diceTwo = 5;
      break;
    case SIZE_COLOSSAL:
      diceTwo = 6;
      break;
    default:
      diceTwo = 1;
      break;
    }
    if (IS_MANTICORE(ch))
    {
      diceOne = 3 + (CLASS_LEVEL(ch, CLASS_SHIFTER) / 2);
      diceTwo = 4;
    }
    if (IS_PIXIE(ch))
    {
      diceOne = 2;
      diceTwo = 2 + (CLASS_LEVEL(ch, CLASS_SHIFTER) / 2);
    }
  }
  else if (IS_MORPHED(ch))
  {
    diceOne = 2;
    diceTwo = 6;
  }
  else if (affected_by_spell(ch, SKILL_DRHRT_CLAWS) && attack_type != ATTACK_TYPE_PRIMARY_EVO_BITE)
  {
    int draconic_level = get_effective_draconic_bloodline_level(ch);
    diceOne = 1;
    diceTwo = (draconic_level >= 7) ? 6 : 4;
  }
  else if (!is_ranged && wielded && GET_OBJ_TYPE(wielded) == ITEM_WEAPON)
  {
    // weapon
    if (is_monk_weapon(wielded) && CLASS_LEVEL(ch, CLASS_MONK) > 0)
    {
      int mOne, mTwo;
      compute_barehand_dam_dice(ch, &mOne, &mTwo);
      diceOne = GET_OBJ_VAL(wielded, 1);
      diceTwo = GET_OBJ_VAL(wielded, 2);
      if ((mOne * mTwo) > (diceOne * diceTwo))
      {
        diceOne = mOne;
        diceTwo = mTwo;
      }
    }
    else
    {
      diceOne = GET_OBJ_VAL(wielded, 1);
      diceTwo = GET_OBJ_VAL(wielded, 2);
    }
  }
  else if (is_ranged)
  { // ranged weapon
    diceOne = GET_OBJ_VAL(wielded, 1);
    diceTwo = GET_OBJ_VAL(wielded, 2);
  }
  else if (is_evolution_attack(attack_type))
  {
    diceOne = 1;
    switch (attack_type)
    {
    case ATTACK_TYPE_PRIMARY_EVO_BITE:
    case ATTACK_TYPE_PRIMARY_EVO_GORE:
    case ATTACK_TYPE_PRIMARY_EVO_RAKE:
    case ATTACK_TYPE_PRIMARY_EVO_TAIL_SLAP:
      switch (GET_SIZE(ch))
      {
      case SIZE_LARGE:
        diceTwo = 8;
        break;
      case SIZE_HUGE:
        diceTwo = 10;
        break;
      case SIZE_COLOSSAL:
        diceTwo = 12;
        break;
      default:
        diceTwo = 6;
        break;
      }
      break;
    case ATTACK_TYPE_PRIMARY_EVO_CLAWS:
    case ATTACK_TYPE_PRIMARY_EVO_HOOVES:
    case ATTACK_TYPE_PRIMARY_EVO_PINCERS:
    case ATTACK_TYPE_PRIMARY_EVO_STING:
    case ATTACK_TYPE_PRIMARY_EVO_TENTACLE:
    case ATTACK_TYPE_PRIMARY_EVO_REND:
    case ATTACK_TYPE_PRIMARY_EVO_TRAMPLE:
      switch (GET_SIZE(ch))
      {
      case SIZE_LARGE:
        diceTwo = 6;
        break;
      case SIZE_HUGE:
        diceTwo = 8;
        break;
      case SIZE_COLOSSAL:
        diceTwo = 10;
        break;
      default:
        diceTwo = 4;
        break;
      }
      break;
    case ATTACK_TYPE_PRIMARY_EVO_WING_BUFFET:
      switch (GET_SIZE(ch))
      {
      case SIZE_LARGE:
        diceTwo = 4;
        break;
      case SIZE_HUGE:
        diceTwo = 6;
        break;
      case SIZE_COLOSSAL:
        diceTwo = 8;
        break;
      default:
        diceTwo = 3;
        break;
      }
      break;
    }
  }
  else
  { // barehand
    compute_barehand_dam_dice(ch, &diceOne, &diceTwo);
  }

  /* display modes */
  if (mode == MODE_DISPLAY_PRIMARY || mode == MODE_DISPLAY_OFFHAND || mode == MODE_DISPLAY_RANGED)
  {
    send_to_char(ch, "Threat Range: %d, ", determine_threat_range(ch, wielded, NULL));
    send_to_char(ch, "Critical Multiplier: %d, ", determine_critical_multiplier(ch, wielded, NULL));
    send_to_char(ch, "Damage Dice: %dD%d, ", diceOne, diceTwo);
  }

  /* mods */

  /* Perfect Kill: maximum damage on auto-crit */
  if (!IS_NPC(ch) && ch->char_specials.perfect_kill_active)
  {
    return (diceOne * diceTwo); /* max damage! */
  }

  if ((HAS_FEAT(ch, FEAT_UNSTOPPABLE_STRIKE) * 5) >= rand_number(1, 100))
  { /* Check the weapon type, make sure it matches. */
    if (((wielded != NULL) &&
         HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_FOCUS),
                         weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily)) ||
        ((wielded == NULL) && HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_FOCUS),
                                              weapon_list[WEAPON_TYPE_UNARMED].weaponFamily)))
      return (diceOne * diceTwo); /* max damage! */
  }

  if (victim && affected_by_spell(victim, PSIONIC_BRUTALIZE_WOUNDS))
  {
    if (get_char_affect_modifier(victim, PSIONIC_BRUTALIZE_WOUNDS, APPLY_SPECIAL) ==
        BRUTALIZE_WOUNDS_SAVE_SUCCESS)
      return dice(diceOne, diceTwo) + diceOne;
    else
      return (diceOne * diceTwo) + diceOne; /* max damage! And more! */
  }

  if (VITAL_STRIKING(ch))
  {
    if (HAS_FEAT(ch, FEAT_GREATER_VITAL_STRIKE))
      diceOne *= 4;
    else if (HAS_FEAT(ch, FEAT_IMPROVED_VITAL_STRIKE))
      diceOne *= 3;
    else if (HAS_FEAT(ch, FEAT_VITAL_STRIKE))
      diceOne *= 2;
  }

  return dice(diceOne, diceTwo);
}

/* simple test for testing (confirming) critical hit */
int is_critical_hit(struct char_data *ch, struct obj_data *wielded, int diceroll, int calc_bab,
                    int victim_ac, struct char_data *victim, int spell_threat)
{
  int threat_range, confirm_die = bloodline_conviction_roll(ch, d20(ch), BLOODLINE_ROLL_ATTACK), confirm_roll = confirm_die + calc_bab;
  int powerful_being = 0;

  if (victim && affected_by_spell(victim, PSIONIC_EXPOSE_WEAKNESS))
    confirm_roll += 4;

  /* Critical Awareness perk bonuses (Fighter) */
  if (has_perk(ch, PERK_FIGHTER_CRITICAL_AWARENESS_1))
  {
    confirm_roll += 1;
  }
  if (has_perk(ch, PERK_FIGHTER_CRITICAL_AWARENESS_2))
  {
    confirm_roll += 1;
  }

  /* Vital Strike perk bonuses (Rogue) */
  if (!IS_NPC(ch))
  {
    int crit_bonus = get_perk_critical_confirmation_bonus(ch);
    if (crit_bonus > 0)
      confirm_roll += crit_bonus;
  }

  /* Bard Swashbuckler: Supreme Style crit confirmation bonus (Tier 4 Capstone) */
  if (!IS_NPC(ch))
  {
    int supreme_style_crit_bonus = get_bard_supreme_style_crit_confirm_bonus(ch);
    if (supreme_style_crit_bonus > 0)
      confirm_roll += supreme_style_crit_bonus;
  }

  /* new code to help really powerful beings overcome checks here */
  if (IS_POWERFUL_BEING(ch))
  {
    /* base 5% chance of overcoming defense */
    powerful_being = 5;
    /* every level above 30 gives another 2% */
    powerful_being += (GET_LEVEL(ch) - (LVL_IMMORT - 1)) * 2;
  }

  if (FIGHTING(ch) && CLASS_LEVEL(ch, CLASS_INQUISITOR) >= 10 &&
      is_judgement_possible(ch, FIGHTING(ch), INQ_JUDGEMENT_JUSTICE))
    confirm_roll += get_judgement_bonus(ch, INQ_JUDGEMENT_JUSTICE);
  if (FIGHTING(ch) && CLASS_LEVEL(FIGHTING(ch), CLASS_INQUISITOR) >= 10 &&
      is_judgement_possible(FIGHTING(ch), ch, INQ_JUDGEMENT_PROTECTION))
    confirm_roll -= get_judgement_bonus(FIGHTING(ch), INQ_JUDGEMENT_PROTECTION);

  if (FIGHTING(ch) && KNOWS_DISCOVERY(FIGHTING(ch), ALC_DISC_PRESERVE_ORGANS) && fortification_blocks(FIGHTING(ch), 4) &&
      !(FIGHTING(ch)->preserve_organs_procced))
  {
    if (!IS_POWERFUL_BEING(ch))
    {
      FIGHTING(ch)->preserve_organs_procced = TRUE;
      return FALSE;
    }
    if (rand_number(1, 100) > powerful_being)
    {
      FIGHTING(ch)->preserve_organs_procced = TRUE;
      return FALSE;
    }

    /* we get here, the powerful being beat it */
  }

  if (FIGHTING(ch) && (affected_by_spell(FIGHTING(ch), PSIONIC_BODY_OF_IRON) ||
                       affected_by_spell(FIGHTING(ch), PSIONIC_SHADOW_BODY)))
  {
    if (!IS_POWERFUL_BEING(ch))
    {
      return FALSE;
    }
    if (rand_number(1, 100) <= powerful_being)
    {
      return FALSE;
    }

    /* we get here, the powerful being beat it */
  }

  threat_range = spell_threat ? spell_threat : determine_threat_range(ch, wielded, victim);

  if (diceroll >= threat_range)
  { /* critical potential? */

    if (HAS_FEAT(ch, FEAT_POWER_CRITICAL))
    { /* Check the weapon type, make sure it matches. */
      if (((wielded != NULL) &&
           HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_POWER_CRITICAL),
                           weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily)) ||
          ((wielded == NULL) && HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_POWER_CRITICAL),
                                                weapon_list[WEAPON_TYPE_UNARMED].weaponFamily)))
        confirm_roll += 4;
    }

    if (HAS_FEAT(ch, FEAT_WEAPON_TRAINING))
    {
      confirm_roll += HAS_FEAT(ch, FEAT_WEAPON_TRAINING) * 2;
    }

    /* high level mobs get a bonus! */
    if (IS_NPC(ch) && GET_LEVEL(ch) > 30)
    {
      confirm_roll += (GET_LEVEL(ch) - 30) * 2;
    }

    if (victim && HAS_FEAT(victim, FEAT_DESTINY_REALIZED))
      return confirm_die == 20;
    if ((spell_threat && HAS_FEAT(ch, FEAT_DESTINY_REALIZED)) ||
        confirm_roll >= victim_ac ||
        affected_by_spell(ch, AFFECT_PLANAR_SOUL_SURGE)) /* confirm critical */
      return 1;                                          /* yep, critical! */
  }

  return 0; /* nope, no critical */
}

/* you are going to arrive here from an attack, or viewing mode
 * We have two functions: compute_hit_damage() and compute_damage_bonus() that
 * both basically will compute how much damage a given hit will do or display
 * how much damage potential you have (attacks command).  What is the difference?
 *   Compute_hit_damage() basically calculates bonus damage that will not be
 * displayed, compute_damage_bonus() calculates bonus damage that will be
 * displayed.  compute_hit_damage() always calls compute_damage_bonus() */

/* #define MODE_NORMAL_HIT       0
   #define MODE_DISPLAY_PRIMARY  2
   #define MODE_DISPLAY_OFFHAND  3
   #define MODE_DISPLAY_RANGED   4
 * Valid attack_type(s) are:
 *   ATTACK_TYPE_PRIMARY       : Primary hand attack.
 *   ATTACK_TYPE_OFFHAND       : Offhand attack.
 *   ATTACK_TYPE_RANGED        : Ranged attack.
 *   ATTACK_TYPE_UNARMED       : Unarmed attack.
 *   ATTACK_TYPE_TWOHAND       : Two-handed weapon attack.
 *   ATTACK_TYPE_PRIMARY_SNEAK : impromptu sneak attack, primary hand
 *   ATTACK_TYPE_OFFHAND_SNEAK : impromptu sneak attack, offhand  */
int compute_hit_damage(struct char_data *ch, struct char_data *victim, int w_type, int diceroll,
                       int mode, bool is_critical, int attack_type, int dam_type)
{
  int dam = 0, damage_holder = 0, base_weapon_damage = 0;
  int loop = 1, foundation_damage = 0;
  legendary_foundations_refresh(ch);
  struct obj_data *wielded = NULL;

  /* redundancy necessary due to sometimes arriving here without going through
   * hit()*/
  if (attack_type == ATTACK_TYPE_UNARMED || is_evolution_attack(attack_type) || IS_WILDSHAPED(ch) ||
      IS_MORPHED(ch))
    wielded = NULL;
  else
    wielded = get_wielded(ch, attack_type);

  struct obj_data melee_profile;
  empty_launcher_melee_profile(ch, &wielded, &melee_profile, attack_type);

  if (GET_EQ(ch, WEAR_WIELD_2H) && mode != MODE_DISPLAY_RANGED && attack_type != ATTACK_TYPE_RANGED)
    attack_type = ATTACK_TYPE_TWOHAND;

  /* calculate how much damage to do with a given hit() */
  if (mode == MODE_NORMAL_HIT)
  {
    /* determine weapon dice damage (or lack of weaopn) */
    dam = compute_dam_dice(ch, victim, wielded, mode, attack_type);
    base_weapon_damage = dam;

    /* rerollable dice also include the extra Champion roll */
    if (HAS_DRAGON_BOND_ABIL(ch, 10, DRAGON_BOND_CHAMPION))
    {
      int extra_roll = compute_dam_dice(ch, victim, wielded, mode, attack_type);
      dam += extra_roll;
      base_weapon_damage += extra_roll;
    }

    /* add any modifers to melee damage: strength, circumstance penalty, fatigue, size, etc etc */
    {
      int ordinary_bonus =
          compute_damage_bonus(ch, victim, wielded, w_type, NO_MOD, mode, attack_type);
      dam += ordinary_bonus;
      foundation_damage = MIN(legendary_foundation_weapon(ch, wielded, true),
                              MAX(0, MAX_DAM_BONUS - ordinary_bonus));
    }

    /* calculate bonus to damage based on target position */
    switch (GET_POS(victim))
    {
    case POS_SITTING:
      dam += 2;
      break;
    case POS_RESTING:
      dam += 4;
      break;
    case POS_SLEEPING:
      dam *= 2;
      break;
    case POS_STUNNED:
      dam *= 1.25;
      break;
    case POS_INCAP:
      dam *= 1.5;
      break;
    case POS_MORTALLYW:
    case POS_DEAD:
      dam *= 1.75;
      break;
    case POS_STANDING:
    case POS_FIGHTING:
    default:
      break;
    }

    if (victim && affected_by_spell(victim, SPELL_HOLY_AURA) &&
        ((IS_OUTSIDER(ch) && IS_EVIL(ch)) || IS_UNDEAD(ch)))
    {
      if (GET_LEVEL(ch) <= 20 || (GET_LEVEL(ch) < 30 && dice(1, 5) == 1) ||
          (GET_LEVEL(ch) >= 30 && dice(1, 10) == 1))
      {
        if (!AFF_FLAGGED(ch, AFF_BLIND) && can_blind(ch) &&
            !savingthrow(victim, ch, SAVING_FORT, 0, AFFECT_HOLY_AURA_RETRIBUTION,
                         compute_divine_level(victim), ABJURATION))
        {
          struct affected_type af = {0};
          new_affect(&af);
          af.spell = AFFECT_HOLY_AURA_RETRIBUTION;
          af.duration = 5;
          SET_BIT_AR(af.bitvector, AFF_BLIND);
          affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
          act("$N's holy aura flashes with holy brilliance, blinding you!", FALSE, ch, 0, victim,
              TO_CHAR);
          act("Your holy aura flashes with holy brilliance, blinding $n!", FALSE, ch, 0, victim,
              TO_VICT);
          act("$N's holy aura flashes with holy brilliance, blinding $n!", FALSE, ch, 0, victim,
              TO_NOTVICT);
        }
      }
    }

    if (victim && HAS_FEAT(ch, FEAT_DEMORALIZING_STRIKE) && !HAS_PERFORMED_DEMORALIZING_STRIKE(ch))
    {
      HAS_PERFORMED_DEMORALIZING_STRIKE(ch) = TRUE;
      if (!is_immune_mind_affecting(ch, victim, FALSE) && !is_immune_fear(ch, victim, FALSE))
      {
        struct affected_type af = {0};
        new_affect(&af);
        af.spell = SPELL_AFFECT_WEAPON_OF_AWE;
        af.duration = 1;
        SET_BIT_AR(af.bitvector, AFF_SHAKEN);
        affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
        act("Your attack demoralized $N!", FALSE, ch, 0, victim, TO_CHAR);
        act("$n's attack has demoralized YOU!", FALSE, ch, 0, victim, TO_VICT);
        act("$n's attack demoralized $N!", FALSE, ch, 0, victim, TO_NOTVICT);
      }
    }

    if (HAS_FEAT(ch, FEAT_DEMORALIZING_STRIKE) && !HAS_PERFORMED_DEMORALIZING_STRIKE(ch))
    {
      HAS_PERFORMED_DEMORALIZING_STRIKE(ch) = TRUE;
      if (!is_immune_mind_affecting(ch, victim, FALSE) && !is_immune_fear(ch, victim, FALSE))
      {
        struct affected_type af = {0};
        new_affect(&af);
        af.spell = SPELL_AFFECT_WEAPON_OF_AWE;
        af.duration = 1;
        SET_BIT_AR(af.bitvector, AFF_SHAKEN);
        affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
        act("Your attack demoralized $N!", FALSE, ch, 0, victim, TO_CHAR);
        act("$n's attack has demoralized YOU!", FALSE, ch, 0, victim, TO_VICT);
        act("$n's attack demoralized $N!", FALSE, ch, 0, victim, TO_NOTVICT);
      }
    }

    damage_holder = dam; /* store so we don't multiply a multiply */

    /* handle critical hit damage here */
    if (is_critical && !IS_IMMUNE_CRITS(ch, victim))
    {
      /* Set flag for Raging Defender perk */
      HIT_BY_CRITICAL(victim) = TRUE;

      /* critical message */
      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "\tW[CRIT!]\tn");
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "\tR[CRIT!]\tn");
      }

      if (victim != ch && HAS_FEAT(ch, FEAT_DEATH_OF_ENEMIES) && HAS_FEAT(ch, FEAT_FAVORED_ENEMY) &&
          !AFF_FLAGGED(victim, AFF_DEATH_WARD))
      {
        if (IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, GET_RACE(victim)) && !is_high_hp_mob(victim) &&
            GET_LEVEL(victim) < 28)
        {
          if (savingthrow(ch, victim, SAVING_FORT, 0, CAST_INNATE, CLASS_LEVEL(ch, CLASS_RANGER),
                          NOSCHOOL))
          {
            send_combat_roll_info(ch, "\tW[DEATH OF ENEMIES]\tn ");
            send_combat_roll_info(victim, "\tR[DEATH OF ENEMIES]\tn ");
            dam += GET_MAX_HIT(victim) * 10;
          }
        }
      }

      // if they have devastating critical we will apply both overwhelming and devastating
      // since overwhelming is a prereq, and this condenses the code required
      if (has_devastating_critical_prereqs(ch, wielded))
      {
        if (IS_NPC(ch) || !PRF_FLAGGED(ch, PRF_CONDENSED))
          send_to_char(ch, "\tW[DEVASTATING!]\tn");
        if (IS_NPC(victim) || !PRF_FLAGGED(victim, PRF_CONDENSED))
          send_to_char(victim, "\tR[DEVASTATING!]\tn");
        for (loop = 1; loop <= MAX(1, determine_critical_multiplier(ch, wielded, victim) - 1);
             loop++)
        {
          // overwhelming critical damage
          dam += dice(1, 6);
          // devastating critical damage
          dam += dice(2, 6);
        }
      }
      else if (has_overwhelming_critical_prereqs(ch, wielded))
      {
        if (IS_NPC(ch) || !PRF_FLAGGED(ch, PRF_CONDENSED))
          send_to_char(ch, "\tW[OVERWHELMING!]\tn");
        if (IS_NPC(victim) || !PRF_FLAGGED(victim, PRF_CONDENSED))
          send_to_char(victim, "\tR[OVERWHELMING!]\tn");
        for (loop = 1; loop <= MAX(1, determine_critical_multiplier(ch, wielded, victim) - 1);
             loop++)
        {
          dam += dice(1, 6);
        }
      }

      if (affected_by_spell(ch, PSIONIC_ABILITY_PSIONIC_FOCUS) && HAS_FEAT(ch, FEAT_CRITICAL_FOCUS))
        dam += 2;

      if (HAS_REAL_FEAT(ch, FEAT_SAVAGE_ATTACKS))
        dam += dice(1, 6);

      /* Devastating Critical perk - adds 1d6 damage on critical hits */
      if (has_perk(ch, PERK_FIGHTER_DEVASTATING_CRITICAL))
      {
        dam += dice(1, 6);
      }

      /* Critical Precision perk - adds precision damage on critical hits */
      if (!IS_NPC(ch))
      {
        int precision_dice = get_perk_critical_precision_damage(ch);
        if (precision_dice > 0)
        {
          dam += dice(precision_dice, 6);
        }
      }

      /* high level mobs are getting a crit bonus here */
      if (IS_NPC(ch) && GET_LEVEL(ch) > 30)
      {
        dam += (GET_LEVEL(ch) - 30) * 5;
      }


      /* critical bonus */
      dam *= determine_critical_multiplier(ch, wielded, victim);

      /* Ranger: Sniper - add +2d6 damage on ranged critical hits (not multiplied) */
      if (!IS_NPC(ch) && wielded)
      {
        int weapon_type = GET_OBJ_VAL(wielded, 0);
        if (IS_SET(weapon_list[weapon_type].weaponFlags, WEAPON_FLAG_RANGED) &&
            has_perk(ch, PERK_RANGER_SNIPER))
        {
          dam += dice(2, 6);
        }
      }

      /* Ranger: Hunter's Mark - add +1d6 damage vs marked target after 5 rounds (ranged only) */
      if (!IS_NPC(ch) && wielded && victim && has_perk(ch, PERK_RANGER_HUNTERS_MARK))
      {
        int weapon_type = GET_OBJ_VAL(wielded, 0);
        if (IS_SET(weapon_list[weapon_type].weaponFlags, WEAPON_FLAG_RANGED) &&
            GET_MARK(ch) == victim && GET_MARK_ROUNDS(ch) >= 5)
        {
          dam += dice(1, 6);
        }
      }

      /* Devastating Critical perk - bonus dice damage on crits */
      if (!IS_NPC(ch))
      {
        int dev_crit_dice = get_berserker_devastating_critical_dice(ch);
        if (dev_crit_dice > 0)
        {
          dam += dice(dev_crit_dice, 6);
        }

        if (has_berserker_blood_frenzy(ch) && affected_by_spell(ch, SKILL_RAGE) &&
            rand_number(1, 100) <= 20)
        {
          struct affected_type af;

          if (affected_by_spell(ch, AFFECT_BERSERKER_BLOOD_FRENZY))
            affect_from_char(ch, AFFECT_BERSERKER_BLOOD_FRENZY);

          new_affect(&af);
          af.spell = AFFECT_BERSERKER_BLOOD_FRENZY;
          af.duration = 3;
          af.location = APPLY_SPECIAL;
          af.modifier = 1;
          af.bonus_type = BONUS_TYPE_CIRCUMSTANCE;
          SET_BIT_AR(af.bitvector, AFF_HASTE);
          affect_to_char(ch, &af);

          send_to_char(ch, "\tRYour blood frenzy explodes into a burst of speed!\tn\r\n");
          act("\tR$n flies into a blood frenzy, moving with terrifying speed!\tn", FALSE, ch, 0, 0,
              TO_ROOM);
        }

        /* Carnage perk - splash damage on crits */
        if (has_berserker_carnage(ch))
        {
          struct char_data *tch = NULL;
          int splash_dam = dam / 4; /* 25% of weapon damage */

          for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
          {
            if (is_player_grouped(tch, ch))
              continue;
            if (tch == ch)
              continue;
            if (tch == victim)
              continue;
            if (!FIGHTING(tch) || !is_player_grouped(FIGHTING(tch), ch))
              continue;

            act("\tR$n's devastating critical causes carnage!\tn", TRUE, ch, 0, tch, TO_VICT);
            epic_destiny_hostile_packet(ch, tch, splash_dam, TYPE_UNDEFINED, DAM_FORCE, FALSE);
          }
        }
      }

      if (has_teamwork_feat(ch, FEAT_PRECISE_FLANKING) && is_flanked(ch, victim))
        dam += dice(1, 6);

      if (victim && affected_by_spell(ch, SPELL_WEAPON_OF_AWE) &&
          !affected_by_spell(victim, SPELL_AFFECT_WEAPON_OF_AWE))
      {
        if (!is_immune_mind_affecting(ch, victim, FALSE) && !is_immune_fear(ch, victim, FALSE))
        {
          struct affected_type af = {0};
          new_affect(&af);
          af.spell = SPELL_AFFECT_WEAPON_OF_AWE;
          af.duration = 1;
          SET_BIT_AR(af.bitvector, AFF_SHAKEN);
          affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
          act("Your attack causes $N to become shaken!", FALSE, ch, 0, victim, TO_CHAR);
          act("$n's attack causes YOU to become shaken!", FALSE, ch, 0, victim, TO_VICT);
          act("$n's attack causes $N to become shaken!", FALSE, ch, 0, victim, TO_NOTVICT);
        }
      }

      /* duelist crippling critical: light armor and free hand: 1d4 str dam, 1d4 dex dam,
       * 4 penalty to saves, 4 penalty to AC, 2d4 bleed damage and 2d4 drain moves */
      if (HAS_FEAT(ch, FEAT_CRIPPLING_CRITICAL) && HAS_FREE_HAND(ch) &&
          compute_gear_armor_type(ch) <= ARMOR_TYPE_LIGHT)
      {
        struct mud_event_data *pMudEvent = NULL;
        struct affected_type af = {0};

        /* has event?  then we increment the events svariable */
        if ((pMudEvent = char_has_mud_event(victim, eCRIPPLING_CRITICAL)))
        {
          int crippling_critical_var = 0;
          char buf[20] = {'\0'}; /* Increased to handle all int values */

          crippling_critical_var = atoi((char *)pMudEvent->sVariables);
          crippling_critical_var++;
          snprintf(buf, sizeof(buf), "%d", crippling_critical_var);
          if (pMudEvent->sVariables) /* need to free memory if we changing it */
            free(pMudEvent->sVariables);
          pMudEvent->sVariables = strdup(buf);
        }
        else
        { /* no event, so make one */
          pMudEvent = new_mud_event(eCRIPPLING_CRITICAL, victim, "1");
          /* create and attach new event, apply the first effect */
          attach_mud_event(pMudEvent, 60 * PASSES_PER_SEC);
        }

        /* dummy check */
        if (!pMudEvent)
          ;
        else
        {
          /* decide on the effect to drop */

          if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
          {
          }
          else
          {
            act("\tRYou strike $N with a crippling critical!\tn", FALSE, ch, NULL, victim, TO_CHAR);
          }

          if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
          {
          }
          else
          {
            act("\tr$n strikes you with a crippling critical!\tn", FALSE, ch, NULL, victim,
                TO_VICT);
          }

          act("\tr$n strikes $N with a crippling critical!\tn", ACT_CONDENSE_VALUE, ch, NULL,
              victim, TO_NOTVICT);

          switch (atoi((char *)pMudEvent->sVariables))
          {
          case 1: /* 1d4 strength damage */
            new_affect(&af);
            af.spell = SKILL_CRIPPLING_CRITICAL;
            af.location = APPLY_STR;
            af.modifier = -dice(1, 4);
            af.duration = MAX(1, (int)(event_time(pMudEvent->pEvent) / 60));
            SET_BIT_AR(af.bitvector, AFF_CRIPPLING_CRITICAL);
            affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
            break;
          case 2: /* 1d4 dexterity damage */
            new_affect(&af);
            af.spell = SKILL_CRIPPLING_CRITICAL;
            af.location = APPLY_DEX;
            af.modifier = -dice(1, 4);
            af.duration = MAX(1, (int)(event_time(pMudEvent->pEvent) / 60));
            SET_BIT_AR(af.bitvector, AFF_CRIPPLING_CRITICAL);
            affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
            break;
          case 3: /* -4 penalty to fortitude saves */
            new_affect(&af);
            af.spell = SKILL_CRIPPLING_CRITICAL;
            af.location = APPLY_SAVING_FORT;
            af.modifier = -4;
            af.duration = MAX(1, (int)(event_time(pMudEvent->pEvent) / 60));
            SET_BIT_AR(af.bitvector, AFF_CRIPPLING_CRITICAL);
            affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
            break;
          case 4: /* -4 penalty to reflex saves */
            new_affect(&af);
            af.spell = SKILL_CRIPPLING_CRITICAL;
            af.location = APPLY_SAVING_REFL;
            af.modifier = -4;
            af.duration = MAX(1, (int)(event_time(pMudEvent->pEvent) / 60));
            SET_BIT_AR(af.bitvector, AFF_CRIPPLING_CRITICAL);
            affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
            break;
          case 5: /* -4 penalty to will saves */
            new_affect(&af);
            af.spell = SKILL_CRIPPLING_CRITICAL;
            af.location = APPLY_SAVING_WILL;
            af.modifier = -4;
            af.duration = MAX(1, (int)(event_time(pMudEvent->pEvent) / 60));
            SET_BIT_AR(af.bitvector, AFF_CRIPPLING_CRITICAL);
            affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
            break;
          case 6: /* -4 penalty to AC */
            new_affect(&af);
            af.spell = SKILL_CRIPPLING_CRITICAL;
            af.location = APPLY_AC_NEW;
            af.modifier = -4;
            af.duration = MAX(1, (int)(event_time(pMudEvent->pEvent) / 60));
            SET_BIT_AR(af.bitvector, AFF_CRIPPLING_CRITICAL);
            affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
            break;
          default: /* 2d4 bleed damage and 20d4 moves drain */
            GET_MOVE(victim) -= dice(20, 4);
            dam += dice(2, 4);
            break;
          }
        }
      } /* end crippling critical */

      /* raging critical feat */
      if (HAS_FEAT(ch, FEAT_RAGING_CRITICAL) && affected_by_spell(ch, SKILL_RAGE))
      {
        /*fail*/ if ((GET_SIZE(ch) - GET_SIZE(victim)) >= 2)
        {
          ;
        }
        /*fail*/ else if ((GET_SIZE(victim) - GET_SIZE(ch)) >= 2)
        {
          ;
        }
        /*fail*/ else if (GET_POS(victim) <= POS_SITTING)
        {
          ;
        }
        /*fail*/ else if (IS_INCORPOREAL(victim))
        {
          ;
        }
        /*fail*/ else if (MOB_FLAGGED(victim, MOB_NOBASH))
        {
          ;
        }
        /*fail*/ else if (MOB_FLAGGED(victim, MOB_NOKILL) || !is_mission_mob(ch, victim))
        {
          ;
        }
        /*fail*/ else if (ROOM_FLAGGED(IN_ROOM(ch), ROOM_SINGLEFILE) &&
                          ch->next_in_room != victim && victim->next_in_room != ch)
        {
          ;
        }
        else
        { /*success!*/
          send_to_char(ch, "\tW[Raging CRIT!]\tn");
          perform_knockdown(ch, victim, SKILL_BASH, true, true);
        }
      }
    } /* END critical hit */

    if (AFF_FLAGGED(ch, AFF_CHARGING) && affected_by_spell(ch, AFFECT_BERSERKER_DEATH_FROM_ABOVE))
    {
      dam += damage_holder;

      if (victim)
      {
        act("\tY[\tRDEATH FROM ABOVE\tY]\tn You crash into $N with bone-rattling force!", FALSE, ch,
            0, victim, TO_CHAR);
        act("\tY[\tRDEATH FROM ABOVE\tY]\tn $n crashes into you with bone-rattling force!", FALSE,
            ch, 0, victim, TO_VICT);
        act("\tY[\tRDEATH FROM ABOVE\tY]\tn $n crashes into $N with bone-rattling force!", FALSE,
            ch, 0, victim, TO_NOTVICT);
      }
    }

    /* mounted charging character using charging weapons, whether this goes up
     * top or bottom of dam calculation can have a dramatic effect on this number */
    if (AFF_FLAGGED(ch, AFF_CHARGING) && RIDING(ch))
    {
      /* Savage Charge perk - triple damage and knockdown (once per rage, automatic) */
      if (has_berserker_savage_charge(ch) && affected_by_spell(ch, SKILL_RAGE) &&
          !char_has_mud_event(ch, eSAVAGE_CHARGE_USED))
      {
        dam += damage_holder * 2; /* triple total damage (base + 2x) */
        attach_mud_event(new_mud_event(eSAVAGE_CHARGE_USED, ch, NULL),
                         60 * PASSES_PER_SEC); /* Mark as used this rage */

        /* Knockdown with no save - but check NOBASH */
        if (victim && (!IS_NPC(victim) || !MOB_FLAGGED(victim, MOB_NOBASH)))
        {
          change_position(victim, POS_SITTING);
          victim->legendary_knockdown = true;
          act("\tY[\tRSAVAGE CHARGE\tY]\tn Your devastating charge \tRDESTROYS\tn $N, knocking $M "
              "to the ground!",
              FALSE, ch, 0, victim, TO_CHAR);
          act("\tY[\tRSAVAGE CHARGE\tY]\tn $n's devastating charge \tRDESTROYS\tn you, knocking "
              "you to the ground!",
              FALSE, ch, 0, victim, TO_VICT);
          act("\tY[\tRSAVAGE CHARGE\tY]\tn $n's devastating charge \tRDESTROYS\tn $N!", FALSE, ch,
              0, victim, TO_NOTVICT);
        }
        else if (victim && MOB_FLAGGED(victim, MOB_NOBASH))
        {
          act("\tY[\tRSAVAGE CHARGE\tY]\tn Your devastating charge hits $N, but $E resists being "
              "knocked down!",
              FALSE, ch, 0, victim, TO_CHAR);
        }
      }
      else if (HAS_FEAT(ch, FEAT_SPIRITED_CHARGE))
      { /* mounted, charging with spirited charge feat */
        if (wielded && HAS_WEAPON_FLAG(wielded, WEAPON_FLAG_CHARGE))
        { /* with lance too */
          if (DEBUGMODE)
          {
            send_to_char(ch, "DEBUG: Weapon Charge Flag Working on Lance!\r\n");
          }
          dam += damage_holder * 2; /* x3 */
        }
        else
        {
          dam += damage_holder; /* x2 */
        }
      }
      else if (wielded && HAS_WEAPON_FLAG(wielded, WEAPON_FLAG_CHARGE))
      { /* mounted charging, no feat, but with lance */
        if (DEBUGMODE)
        {
          send_to_char(ch, "DEBUG: Weapon Charge Flag Working on Lance!\r\n");
        }
        dam += damage_holder; /* x2 */
      }

      /* handle acrobatic charge */
    }
    else if (AFF_FLAGGED(ch, AFF_CHARGING) && !RIDING(ch) && HAS_FEAT(ch, FEAT_ACROBATIC_CHARGE))
    {
      dam += 4;
    }

    if (AFF_FLAGGED(ch, AFF_CHARGING) && HAS_DRAGON_BOND_ABIL(ch, 10, DRAGON_BOND_KIN))
    {
      dam += 10;
      if (victim && ((d20(ch) + compute_cmb(ch, COMBAT_MANEUVER_TYPE_KNOCKDOWN) +
                      legendary_technique_maneuver(ch, COMBAT_MANEUVER_TYPE_KNOCKDOWN, false)) >
                     (d20(victim) + compute_cmd(victim, COMBAT_MANEUVER_TYPE_KNOCKDOWN) +
                      legendary_technique_maneuver(victim, COMBAT_MANEUVER_TYPE_KNOCKDOWN, true))))
      {
        change_position(victim, POS_SITTING);
        victim->legendary_knockdown = true;
        act("You knock $N to the ground!", FALSE, ch, 0, victim, TO_CHAR);
        act("$n knocks You to the ground!", FALSE, ch, 0, victim, TO_VICT);
        act("$n knocks $N to the ground!", FALSE, ch, 0, victim, TO_NOTVICT);
      }
    }

    /* Add additional damage dice from weapon special abilities. - Ornir */
    if ((wielded || using_monk_gloves(ch)) && FIGHTING(ch))
    {
      if (!wielded)
        wielded = GET_EQ(ch, WEAR_HANDS);

      /* process weapon abilities - critical */
      if (is_critical && !IS_IMMUNE_CRITS(ch, victim))
        process_weapon_abilities(wielded, ch, victim, ACTMTD_ON_CRIT, NULL);

      /*chaotic weapon*/
      if ((obj_has_special_ability(wielded, WEAPON_SPECAB_ANARCHIC) ||
           HAS_FEAT(ch, FEAT_CHAOTIC_WEAPON)) &&
          ((IS_LG(victim)) || (IS_LN(victim)) || (IS_LE(victim)) ||
           (IS_NPC(victim) && HAS_SUBRACE(victim, SUBRACE_LAWFUL))))
      {
        send_combat_roll_info(ch, "\tW[CHAOS]\tn ");
        send_combat_roll_info(victim, "\tR[CHAOS]\tn ");
        dam += dice(2, 6);
      }
      if (HAS_FEAT(ch, FEAT_CHAOTIC_RAGE) && affected_by_spell(ch, SKILL_RAGE) &&
          ((IS_LG(victim)) || (IS_LN(victim)) || (IS_LE(victim)) ||
           (IS_NPC(victim) && HAS_SUBRACE(victim, SUBRACE_LAWFUL))))
      {
        send_combat_roll_info(ch, "\tW[CHAOTIC RAGE]\tn ");
        send_combat_roll_info(victim, "\tR[CHAOTIC RAGE]\tn ");
        dam += dice(2, 6);
      }
      /*lawful weapon*/
      if ((obj_has_special_ability(wielded, WEAPON_SPECAB_AXIOMATIC) ||
           HAS_FEAT(ch, FEAT_LAWFUL_WEAPON)) &&
          ((IS_CG(victim)) || (IS_CN(victim)) || (IS_CE(victim)) ||
           (IS_NPC(victim) && HAS_SUBRACE(victim, SUBRACE_CHAOTIC))))
      {
        send_combat_roll_info(ch, "\tW[LAW]\tn ");
        send_combat_roll_info(victim, "\tR[LAW]\tn ");
        dam += dice(2, 6);
      }
      /*evil weapon*/
      if ((obj_has_special_ability(wielded, WEAPON_SPECAB_UNHOLY) ||
           HAS_FEAT(ch, FEAT_EVIL_SCYTHE)) &&
          ((IS_CG(victim)) || (IS_NG(victim)) || (IS_LG(victim)) ||
           (IS_NPC(victim) && HAS_SUBRACE(victim, SUBRACE_GOOD))))
      {
        send_combat_roll_info(ch, "\tW[EVIL]\tn ");
        send_combat_roll_info(victim, "\tR[EVIL]\tn ");
        dam += dice(2, 6);
      }
      /*good weapon*/
      if ((obj_has_special_ability(wielded, WEAPON_SPECAB_HOLY) || HAS_FEAT(ch, FEAT_GOOD_LANCE)) &&
          ((IS_CE(victim)) || (IS_NE(victim)) || (IS_LE(victim)) ||
           (IS_NPC(victim) && HAS_SUBRACE(victim, SUBRACE_EVIL))))
      {
        send_combat_roll_info(ch, "\tW[GOOD]\tn ");
        send_combat_roll_info(victim, "\tR[GOOD]\tn ");
        dam += dice(2, 6);
      }
      /*bane weapon*/
      if (affected_by_spell(ch, ABILITY_AFFECT_BANE_WEAPON))
      {
        if ((IS_NPC(victim) && (GET_RACE(victim) == GET_BANE_TARGET_TYPE(ch)) &&
             GET_RACE(victim) != RACE_TYPE_UNDEFINED) ||
            (!IS_NPC(victim) && (GET_BANE_TARGET_TYPE(ch) == RACE_TYPE_HUMANOID)))
        {
          send_combat_roll_info(ch, "\tW[BANE]\tn ");
          send_combat_roll_info(victim, "\tR[BANE]\tn ");
          dam += dice(
              HAS_FEAT(ch, FEAT_PERFECT_JUDGEMENT) ? 6 : (HAS_FEAT(ch, FEAT_GREATER_BANE) ? 4 : 2),
              6);
        }
      }
      /*bane weapon*/
      if ((obj_has_special_ability(wielded, WEAPON_SPECAB_BANE)))
      {
        /* Check the values in the special ability record for the NPCRACE and SUBRACE. */
        int *value = get_obj_special_ability(wielded, WEAPON_SPECAB_BANE)->value;
        if ((GET_RACE(victim) == value[0]) && (!value[1] || HAS_SUBRACE(victim, value[1])))
        {
          send_combat_roll_info(ch, "\tW[BANE]\tn ");
          send_combat_roll_info(victim, "\tR[BANE]\tn ");
          dam += dice(2, 6);
        }
      }
      /*bane weapon*/
      if (victim != ch && HAS_FEAT(ch, FEAT_BANE_OF_ENEMIES) && HAS_FEAT(ch, FEAT_FAVORED_ENEMY))
      {
        if (!IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, RACE_TYPE_HUMANOID))
        {
          send_combat_roll_info(ch, "\tW[BANE]\tn ");
          send_combat_roll_info(victim, "\tR[BANE]\tn ");
          dam += dice(2, 6);
        }
        else if (IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, GET_RACE(victim)))
        {
          send_combat_roll_info(ch, "\tW[BANE]\tn ");
          send_combat_roll_info(victim, "\tR[BANE]\tn ");
          dam += dice(2, 6);
        }
      }

      /* Nature's Wrath: +2d8 damage if affected */
      if (affected_by_spell(ch, SKILL_APPLY_NATURES_WRATH_DAMAGE))
      {
        dam += dice(2, 8);
        send_combat_roll_info(ch, "\tG[Nature's Wrath +%ddmg]\tn ", dam);
        send_combat_roll_info(victim, "\tG[Nature's Wrath +%ddmg]\tn ", dam);
      }

    } /* end wielded */

    /* calculate weapon damage for _display_ purposes */
  }
  else if (mode == MODE_DISPLAY_PRIMARY || mode == MODE_DISPLAY_OFFHAND ||
           mode == MODE_DISPLAY_RANGED)
  {
    /* calculate dice */
    dam = compute_dam_dice(ch, ch, wielded, mode, attack_type);
    /* modifiers to melee damage */
    dam += compute_damage_bonus(ch, ch, wielded, TYPE_UNDEFINED_WTYPE, NO_MOD, mode, attack_type);
  }

  /* Hunter's Precision: reroll damage and keep the higher result */
  if (mode == MODE_NORMAL_HIT && !IS_NPC(ch))
  {
    int precision_chance = get_inquisitor_hunters_precision_chance(ch);
    if (precision_chance > 0 && rand_number(1, 100) <= precision_chance)
    {
      int reroll_damage = compute_dam_dice(ch, victim, wielded, mode, attack_type);

      /* include the dragon champion extra dice if applicable */
      if (HAS_DRAGON_BOND_ABIL(ch, 10, DRAGON_BOND_CHAMPION))
      {
        reroll_damage += compute_dam_dice(ch, victim, wielded, mode, attack_type);
      }

      int rerolled_total = dam - base_weapon_damage + reroll_damage;
      if (rerolled_total > dam)
      {
        dam = rerolled_total;
        send_to_char(ch, "Your hunter's precision lets you strike harder!\r\n");
      }
    }
  }

  /* Inquisitor Instant Death: 3% proc chance on hit vs studied target */
  if (mode == MODE_NORMAL_HIT && !IS_NPC(ch) && victim && !(IS_NPC(victim) && (victim->monster_amorphous || (victim->monster_fortification && is_immune_to_crits(ch,victim)))) && has_inquisitor_instant_death(ch) &&
      is_inquisitor_studied_target(ch, victim))
  {
    if (rand_number(1, 100) <= 3) /* 3% chance */
    {
      /* Fort save DC = 10 + half level + Wis modifier */
      int dc = 10 + (GET_LEVEL(ch) / 2) + GET_WIS_BONUS(ch);
      char buf[200];
      if (!savingthrow(ch, victim, SAVING_FORT, dc, CAST_INNATE, CLASS_LEVEL(ch, CLASS_INQUISITOR),
                       NOSCHOOL))
      {
        /* Failed save: +15d6 damage */
        int extra_dice = dice(15, 6);
        dam += extra_dice;
        snprintf(buf, sizeof(buf),
                 "\tWYou deliver a grevious strike on $N with perfect precision! [+%d damage]\tn",
                 extra_dice);
        act(buf, FALSE, ch, NULL, victim, TO_CHAR);
        snprintf(buf, sizeof(buf),
                 "\tW$n delivers a grevious strike on you perfect precision! [+%d damage]\tn",
                 extra_dice);
        act(buf, FALSE, ch, NULL, victim, TO_VICT | TO_SLEEP);
        snprintf(buf, sizeof(buf),
                 "\tW$n delivers a grevious strike on $N with perfect precision! [+%d damage]\tn",
                 extra_dice);
        act(buf, FALSE, ch, 0, victim, TO_NOTVICT);
      }
      else
      {
        /* Successful save: +8d6 damage */
        int extra_dice = dice(8, 6);
        dam += extra_dice;
        snprintf(buf, sizeof(buf),
                 "\tW$N resists your precision strike but takes damage anyway [+%d damage]\tn",
                 extra_dice);
        act(buf, FALSE, ch, NULL, victim, TO_CHAR);
        snprintf(buf, sizeof(buf),
                 "\tWYou resist $n's precision strike but take damage anyway [+%d damage]\tn",
                 extra_dice);
        act(buf, FALSE, ch, NULL, victim, TO_VICT | TO_SLEEP);
        snprintf(buf, sizeof(buf),
                 "\tW$N resists $n's precision strike but takes damage anyway [+%d damage]\tn",
                 extra_dice);
        act(buf, FALSE, ch, 0, victim, TO_NOTVICT);
      }
    }
  }

  if(mode==MODE_NORMAL_HIT && attack_type!=ATTACK_TYPE_ELDRITCH_BLAST &&
      attack_type!=ATTACK_TYPE_PSIONICS && !is_evolution_attack(attack_type) &&
      !ch->char_specials.ranged_touch_roll)
    dam=epic_destiny_weapon_amount(ch,dam);

  /* Flat Force is added once, after critical/position multipliers and procs. */
  if (mode == MODE_NORMAL_HIT)
    dam += foundation_damage;
  return MAX(1, dam); // min damage of 1
}

#define STONESKIN_ABSORB 15
#define IRONSKIN_ABSORB 50
#define EPIC_WARDING_ABSORB 75
#define DARK_BLESSING_ABSORB 10

/* this function takes ch (attacker) against victim (defender) who has
   inflicted dam damage and will reduce damage by X depending on the type
   of 'ward' the defender has (such as stoneskin)
   this will return the modified damage
 * -note- melee only */
int handle_warding(struct char_data *ch, struct char_data *victim, int dam)
{
  int warding = 0;

  if (affected_by_spell(victim, SPELL_STONESKIN))
  {
    return dam;
    /* comment or delete this line above to re-enable old stone skin */

    if (GET_STONESKIN(victim) <= 0)
    {
      send_to_char(victim, "\tDYour skin has reverted from stone!\tn\r\n");
      affect_from_char(victim, SPELL_STONESKIN);
      GET_STONESKIN(victim) = 0;
      return dam;
    }
    warding = MIN(MIN(STONESKIN_ABSORB, GET_STONESKIN(victim)), dam);

    GET_STONESKIN(victim) -= warding;
    dam -= warding;
    if (GET_STONESKIN(victim) <= 0)
    {
      send_to_char(victim, "\tDYour skin has reverted from stone!\tn\r\n");
      affect_from_char(victim, SPELL_STONESKIN);
      GET_STONESKIN(victim) = 0;
    }
    if (dam <= 0)
    {
      send_to_char(victim, "\tWYour skin of stone absorbs the attack!\tn\r\n");
      send_to_char(ch, "\tRYou have failed to penetrate the stony skin of %s!\tn\r\n",
                   PERS(victim, ch));
      act("$n fails to penetrate the stony skin of $N!", FALSE, ch, 0, victim, TO_NOTVICT);
      return -1;
    }
    else
    {
      send_to_char(victim, "\tW<stone:%d/%d>\tn", warding, GET_STONESKIN(victim));
      send_to_char(ch, "\tR<oStone:%d>\tn", warding);
    }
  }
  else if (affected_by_spell(victim, SPELL_IRONSKIN))
  {
    if (GET_STONESKIN(victim) <= 0)
    {
      send_to_char(victim, "\tDYour ironskin has faded!\tn\r\n");
      affect_from_char(victim, SPELL_IRONSKIN);
      GET_STONESKIN(victim) = 0;
      return dam;
    }
    warding = MIN(MIN(IRONSKIN_ABSORB, GET_STONESKIN(victim)), dam);

    GET_STONESKIN(victim) -= warding;
    dam -= warding;
    if (GET_STONESKIN(victim) <= 0)
    {
      send_to_char(victim, "\tDYour ironskin has fallen!\tn\r\n");
      affect_from_char(victim, SPELL_IRONSKIN);
      GET_STONESKIN(victim) = 0;
    }
    if (dam <= 0)
    {
      send_to_char(victim, "\tWYour ironskin absorbs the attack!\tn\r\n");
      send_to_char(ch, "\tRYou have failed to penetrate the ironskin of %s!\tn\r\n",
                   PERS(victim, ch));
      act("$n fails to penetrate the ironskin of $N!", FALSE, ch, 0, victim, TO_NOTVICT);
      return -1;
    }
    else
    {
      send_to_char(victim, "\tW<ironskin:%d/%d>\tn", warding, GET_STONESKIN(victim));
      send_to_char(ch, "\tR<oIronskin:%d>\tn", warding);
    }
  }
  else if (affected_by_spell(victim, SPELL_EPIC_WARDING))
  {
    if (GET_STONESKIN(victim) <= 0)
    {
      send_to_char(victim, "\tDYour ward has fallen!\tn\r\n");
      affect_from_char(victim, SPELL_EPIC_WARDING);
      GET_STONESKIN(victim) = 0;
      return dam;
    }
    warding = MIN(
        MIN(EPIC_WARDING_ABSORB + (epic_ward_surge_active(victim) ? 30 : 0), GET_STONESKIN(victim)),
        dam);

    GET_STONESKIN(victim) -= warding;
    dam -= warding;
    if (GET_STONESKIN(victim) <= 0)
    {
      send_to_char(victim, "\tDYour ward has fallen!\tn\r\n");
      affect_from_char(victim, SPELL_EPIC_WARDING);
      GET_STONESKIN(victim) = 0;
    }
    if (dam <= 0)
    {
      send_to_char(victim, "\tWYour ward absorbs the attack!\tn\r\n");
      send_to_char(victim, "Epic Warding absorbed %d damage; %d absorption remains.\r\n", warding,
                   GET_STONESKIN(victim));
      send_to_char(ch, "\tRYou have failed to penetrate the ward of %s!\tn\r\n", PERS(victim, ch));
      act("$n fails to penetrate the ward of $N!", FALSE, ch, 0, victim, TO_NOTVICT);
      return -1;
    }
    else
    {
      send_to_char(victim, "\tW<ward:%d/%d>\tn", warding, GET_STONESKIN(victim));
      send_to_char(ch, "\tR<oWard:%d>\tn", warding);
    }
  }
  else
  { // has no warding
    return dam;
  }

  return dam;
}
#undef STONESKIN_ABSORB
#undef EPIC_WARDING_ABSORB
#undef IRONSKIN_ABSORB

/* for weapon bypassing damage resistance handling */
bool weapon_bypasses_dr(struct obj_data *weapon, struct damage_reduction_type *dr,
                        struct char_data *ch, int attack_type)
{
  if (dr->spell == SPELL_DEFENDING_BONE && attack_type == ATTACK_TYPE_UNARMED)
    return TRUE; /* Unarmed strikes deal bludgeoning damage. */
  bool passed = FALSE;
  int i = 0;

  for (i = 0; i < MAX_DR_BYPASS; i++)
  {
    if (dr->bypass_cat[i] != DR_BYPASS_CAT_UNUSED)
    {
      switch (dr->bypass_cat[i])
      {
      case DR_BYPASS_CAT_NONE:
        break;
      case DR_BYPASS_CAT_MAGIC:
        if (weapon && IS_SET_AR(GET_OBJ_EXTRA(weapon), ITEM_MAGIC))
          passed = TRUE;
        if ((attack_type == ATTACK_TYPE_PRIMARY_EVO_CLAWS ||
             attack_type == ATTACK_TYPE_PRIMARY_EVO_BITE) &&
            affected_by_spell(ch, SKILL_DRHRT_CLAWS) &&
            get_effective_draconic_bloodline_level(ch) >= 7)
          passed = TRUE;
        if (HAS_EVOLUTION(ch, EVOLUTION_MAGIC_ATTACKS))
          passed = TRUE;
        if (HAS_FEAT(ch, FEAT_ABYSSAL_CLAWS) && CLASS_LEVEL(ch, CLASS_SORCERER) >= 5 &&
            affected_by_spell(ch, AFFECT_ABYSSAL_CLAWS) && attack_type == ATTACK_TYPE_UNARMED)
          passed = TRUE;
        /* Hardened Constructs II: summon attacks count as magic */
        if (AFF2_FLAGGED(ch, AFF2_MAGIC_ATTACKS))
          passed = TRUE;
        break;
      case DR_BYPASS_CAT_MATERIAL:
        if (weapon && GET_OBJ_MATERIAL(weapon) == dr->bypass_val[i])
          passed = TRUE;
        if (dr->bypass_val[i] == MATERIAL_ADAMANTINE &&
            has_perk(ch, PERK_MONK_IMPROVED_UNARMED_STRIKE_III))
          passed = TRUE;
        break;
      case DR_BYPASS_CAT_ALIGNMENT:
        if (dr->bypass_val[i] == DR_ALIGNTYPE_GOOD)
        {
          if (IS_NPC(ch) &&
              (GET_SUBRACE(ch, 0) == SUBRACE_GOOD || GET_SUBRACE(ch, 1) == SUBRACE_GOOD ||
               GET_SUBRACE(ch, 2) == SUBRACE_GOOD))
            passed = true;
          if (HAS_EVOLUTION(ch, EVOLUTION_MAGIC_ATTACKS) && GET_LEVEL(ch) >= 10 && IS_GOOD(ch))
            passed = true;
          /* Blackguard Dark Channel: Smite Good bypasses DR/good */
          if (!IS_NPC(ch) && affected_by_spell(ch, SKILL_SMITE_GOOD) &&
              has_blackguard_dark_channel(ch))
            passed = true;
        }
        else if (dr->bypass_val[i] == DR_ALIGNTYPE_EVIL)
        {
          if (IS_NPC(ch) &&
              (GET_SUBRACE(ch, 0) == SUBRACE_EVIL || GET_SUBRACE(ch, 1) == SUBRACE_EVIL ||
               GET_SUBRACE(ch, 2) == SUBRACE_EVIL))
            passed = true;
          if (HAS_EVOLUTION(ch, EVOLUTION_MAGIC_ATTACKS) && GET_LEVEL(ch) >= 10 && IS_EVIL(ch))
            passed = true;
          /* Profane Weapon Bond: attacks count as evil-aligned for DR bypass */
          if (!IS_NPC(ch) && affected_by_spell(ch, AFFECT_BLACKGUARD_PROFANE_WEAPON_BOND))
            passed = true;
        }
        else if (dr->bypass_val[i] == DR_ALIGNTYPE_LAW)
        {
          if (IS_NPC(ch) &&
              (GET_SUBRACE(ch, 0) == SUBRACE_LAWFUL || GET_SUBRACE(ch, 1) == SUBRACE_LAWFUL ||
               GET_SUBRACE(ch, 2) == SUBRACE_LAWFUL))
            passed = true;
          if (HAS_EVOLUTION(ch, EVOLUTION_MAGIC_ATTACKS) && GET_LEVEL(ch) >= 10 && IS_LAWFUL(ch))
            passed = true;
          if (has_perk(ch, PERK_MONK_IMPROVED_UNARMED_STRIKE_II))
            passed = true;
        }
        else if (dr->bypass_val[i] == DR_ALIGNTYPE_CHAOS)
        {
          if (IS_NPC(ch) &&
              (GET_SUBRACE(ch, 0) == SUBRACE_CHAOTIC || GET_SUBRACE(ch, 1) == SUBRACE_CHAOTIC ||
               GET_SUBRACE(ch, 2) == SUBRACE_CHAOTIC))
            passed = true;
          if (HAS_EVOLUTION(ch, EVOLUTION_MAGIC_ATTACKS) && GET_LEVEL(ch) >= 10 && IS_CHAOTIC(ch))
            passed = true;
        }
        break;
      case DR_BYPASS_CAT_DAMTYPE:
          if (!weapon && ((attack_type == ATTACK_TYPE_UNARMED && dr->bypass_val[i] == DR_DAMTYPE_BLUDGEONING) ||
              (attack_type == ATTACK_TYPE_PRIMARY_EVO_CLAWS && dr->bypass_val[i] == DR_DAMTYPE_SLASHING) ||
              (attack_type == ATTACK_TYPE_PRIMARY_EVO_BITE && dr->bypass_val[i] == DR_DAMTYPE_PIERCING)))
            passed=TRUE;
          if (weapon && (dr->bypass_val[i] == DR_DAMTYPE_BLUDGEONING) &&
                  (HAS_DAMAGE_TYPE(weapon, DAMAGE_TYPE_BLUDGEONING))
                  passed = TRUE;
          else if (weapon && (dr->bypass_val[i] == DR_DAMTYPE_SLASHING) &&
                  (HAS_DAMAGE_TYPE(weapon, DAMAGE_TYPE_SLASHING))
                  passed = TRUE;
          else if (weapon && (dr->bypass_val[i] == DR_DAMTYPE_PIERCING) &&
                  (HAS_DAMAGE_TYPE(weapon, DAMAGE_TYPE_PIERCING))
                  passed = TRUE;

            break;
      }
    }
  }
  return passed;
}

/* this fuction will apply damage reduction to incoming melee damage, it also has a display mode
  ch -> person damaging with possible bypass
  victim -> person being damaged with possible DR
  wielded -> which weapon is producing this damage
  dam -> how much damage is coming in
  return value for non display is the modified damage reduction */
static int apply_damage_reduction_epic(struct char_data *ch, struct char_data *victim,
                                      struct obj_data *wielded, int dam, bool display,
                                      int attack_type, int *epic_credit, bool stone_allowed, bool monster_allowed);
int apply_damage_reduction(struct char_data *ch, struct char_data *victim, struct obj_data *wielded,
                           int dam, bool display, int attack_type)
{
  return apply_damage_reduction_epic(ch, victim, wielded, dam, display, attack_type, NULL, true, true);
}
int apply_damage_reduction_typed(struct char_data *ch, struct char_data *victim, int dam,
                                 int attack_type, int dam_type)
{
  return apply_damage_reduction_typed_context(ch,victim,dam,attack_type,dam_type,TRUE);
}
int apply_damage_reduction_typed_context(struct char_data *ch, struct char_data *victim, int dam,
                                         int attack_type, int dam_type, bool monster_allowed)
{
  bool physical = dam_type == DAM_BLUDGEON || dam_type == DAM_PUNCTURE || dam_type == DAM_SLICE;
  return apply_damage_reduction_epic(ch, victim, NULL, dam, FALSE, attack_type, NULL, physical, monster_allowed && physical);
}
static int apply_damage_reduction_epic(struct char_data *ch, struct char_data *victim,
                                      struct obj_data *wielded, int dam, bool display,
                                      int attack_type, int *epic_credit, bool stone_allowed, bool monster_allowed)
{
  struct damage_reduction_type *dr = NULL, *cur = NULL, church = {0}, destiny = {0}, stone = {0}, monster = {0}, petrified = {0};
  int reduction = 0, church_amount = religion_blessing_value(victim, CHURCH_DR);

  if (church_amount) {
    int critical = HIT_BY_CRITICAL(victim), sneak = HIT_BY_SNEAK_ATTACK(victim);
    /* The legacy flat DR is applied later by damage(). Only contribute the
     * shortfall, then compete with native bypassable DR instead of adding it.
     * Computing the legacy value must not consume the incoming-hit flags. */
    church.amount = MAX(0, church_amount - compute_damage_reduction(victim, 0));
    HIT_BY_CRITICAL(victim) = critical; HIT_BY_SNEAK_ATTACK(victim) = sneak;
    church.max_damage = -1;
    if (church.amount) dr = &church;
  }
  if(MAX(epic_destiny_bonus(victim,ED_DR,0),epic_destiny_undead_dr(victim,ch,wielded,attack_type))>0) {
    int critical=HIT_BY_CRITICAL(victim),sneak=HIT_BY_SNEAK_ATTACK(victim);
    destiny.amount=MAX(0,MAX(epic_destiny_bonus(victim,ED_DR,0),epic_destiny_undead_dr(victim,ch,wielded,attack_type))-compute_damage_reduction(victim,0));
    HIT_BY_CRITICAL(victim)=critical;HIT_BY_SNEAK_ATTACK(victim)=sneak;
    destiny.max_damage=-1;
    if(destiny.amount && (!dr || destiny.amount>dr->amount)) dr=&destiny;
  }
  /* Compete with native DR; keep the three-round pool transient so an expired
   * or logged-out ward cannot leave an orphaned persistent DR entry. */
  if (stone_allowed && victim->char_specials.oracle_stone_iron_until > time(NULL) &&
      victim->char_specials.oracle_stone_iron_remaining > 0)
  {
    stone.amount = MIN(10, victim->char_specials.oracle_stone_iron_remaining);
    stone.max_damage = victim->char_specials.oracle_stone_iron_remaining;
    stone.bypass_cat[0] = DR_BYPASS_CAT_MATERIAL;
    stone.bypass_val[0] = MATERIAL_ADAMANTINE;
    stone.bypass_cat[1] = DR_BYPASS_CAT_UNUSED;
    stone.bypass_cat[2] = DR_BYPASS_CAT_UNUSED;
    if (!weapon_bypasses_dr(wielded, &stone, ch, attack_type) && (!dr || dr->amount < stone.amount)) dr = &stone;
  }
  if (stone_allowed && AFF_FLAGGED(victim,AFF_PETRIFIED)) {
    int critical=HIT_BY_CRITICAL(victim), sneak=HIT_BY_SNEAK_ATTACK(victim);
    petrified.amount=MAX(0,10-compute_damage_reduction(victim,0));
    HIT_BY_CRITICAL(victim)=critical; HIT_BY_SNEAK_ATTACK(victim)=sneak;
    petrified.max_damage=-1; petrified.bypass_cat[0]=DR_BYPASS_CAT_NONE;
    if (petrified.amount && (!dr || dr->amount<petrified.amount)) dr=&petrified;
  }
  if (monster_allowed && IS_NPC(victim) && victim->monster_dr_amount>0)
  {
    int bypass=victim->monster_dr_bypass;
    int critical=HIT_BY_CRITICAL(victim), sneak=HIT_BY_SNEAK_ATTACK(victim);
    monster.amount=MAX(0,victim->monster_dr_amount-compute_damage_reduction(victim,0));
    HIT_BY_CRITICAL(victim)=critical; HIT_BY_SNEAK_ATTACK(victim)=sneak;
    monster.max_damage=-1;
    if (bypass==1) monster.bypass_cat[0]=DR_BYPASS_CAT_MAGIC;
    else if (bypass>=2 && bypass<=4) {
      monster.bypass_cat[0]=DR_BYPASS_CAT_MATERIAL;
      monster.bypass_val[0]=bypass==2 ? MATERIAL_SILVER : bypass==3 ? MATERIAL_COLD_IRON : MATERIAL_ADAMANTINE;
    } else if (bypass>=5 && bypass<=8) {
      monster.bypass_cat[0]=DR_BYPASS_CAT_ALIGNMENT;
      monster.bypass_val[0]=bypass==5 ? DR_ALIGNTYPE_GOOD : bypass==6 ? DR_ALIGNTYPE_EVIL : bypass==7 ? DR_ALIGNTYPE_LAW : DR_ALIGNTYPE_CHAOS;
    } else if (bypass>=9 && bypass<=11) {
      monster.bypass_cat[0]=DR_BYPASS_CAT_DAMTYPE;
      monster.bypass_val[0]=bypass==9 ? DR_DAMTYPE_BLUDGEONING : bypass==10 ? DR_DAMTYPE_SLASHING : DR_DAMTYPE_PIERCING;
    }
    if (monster.amount && !weapon_bypasses_dr(wielded,&monster,ch,attack_type) && (!dr || dr->amount<monster.amount)) dr=&monster;
  }
  for (cur = GET_DR(victim); cur; cur = cur->next)
    if ((cur->spell != SPELL_DEFENDING_BONE || !final_batch_other_dr(victim)) &&
        !weapon_bypasses_dr(wielded, cur, ch, attack_type) && (!dr || dr->amount < cur->amount))
      dr = cur;
  if (!dr) return dam;

  /* Now dr is set to the 'best' DR for the incoming damage. */
  if (weapon_bypasses_dr(wielded, dr, ch, attack_type) == TRUE)
  {
    reduction = 0;
  }
  else
  {
    int effective_dr = dr->amount;
    int previous_dr = effective_dr;
    if (dr == &stone || dr->spell == SPELL_DEFENDING_BONE) effective_dr = MIN(effective_dr, dr->max_damage);
    if (affected_by_spell(victim, AFFECT_EPIC_RUIN))
      effective_dr = MAX(0, effective_dr - 10);

    /* monk DR bypass from perks - applies to unarmed OR monk weapons */
    if (MONK_TYPE(ch) && (is_bare_handed(ch) || (wielded && is_monk_weapon(wielded))))
    {
      int monk_dr_bypass = get_monk_dr_bypass(ch);
      if (monk_dr_bypass > 0)
      {
        effective_dr = MAX(0, effective_dr - monk_dr_bypass);
        if (display)
          send_to_char(ch, "Monk DR bypass: \tG%d\tn (effective DR: %d)\r\n", monk_dr_bypass,
                       effective_dr);
      }
    }

    /* Crushing Blow bypasses 10 DR */
    if (affected_by_spell(ch, SKILL_CRUSHING_BLOW))
    {
      effective_dr = MAX(0, effective_dr - 10);
      if (display)
        send_to_char(ch, "Crushing Blow DR bypass: \tG10\tn (effective DR: %d)\r\n", effective_dr);
    }

    /* Shattering Strike bypasses 15 DR */
    if (affected_by_spell(ch, SKILL_SHATTERING_STRIKE))
    {
      effective_dr = MAX(0, effective_dr - 15);
      if (display)
        send_to_char(ch, "Shattering Strike DR bypass: \tG15\tn (effective DR: %d)\r\n",
                     effective_dr);
    }

    {
      int bypass = epic_credit && wielded ? epic_rage_penetration(ch, attack_type) : 0;
      int existing = previous_dr - effective_dr;
      int extra = MAX(0, bypass - existing);
      if (epic_credit) *epic_credit = MIN(5, existing + MIN(extra, effective_dr));
      effective_dr = MAX(0, effective_dr - extra);
    }
    reduction = MIN(effective_dr, dam);
  }

  if ((reduction > 0) && (dr->max_damage > 0))
  {
    /* Damage the DR...*/
    dr->max_damage -= reduction;
    if (dr == &stone)
    {
      victim->char_specials.oracle_stone_iron_remaining = dr->max_damage;
      if (dr->max_damage <= 0) victim->char_specials.oracle_stone_iron_until = 0;
    }
    if (dr != &stone && dr->max_damage <= 0)
    {
      /* The DR was destroyed!*/
      if (affected_by_spell(victim, dr->spell))
      {
        /* Validate spell number before using it to prevent crashes */
        if (dr->spell >= 0 && dr->spell < TOP_SPELL_DEFINE)
        {
          /* Cache the spell number and wearoff message before removing the affect,
           * as affect_from_char may free the dr structure if it has APPLY_DR */
          int spell_num = dr->spell;
          const char *wearoff_msg = get_wearoff(spell_num);

          affect_from_char(victim, spell_num);

          /* Use cached values instead of dr-> which may be freed */
          if (wearoff_msg)
            send_to_char(victim, "%s\r\n", wearoff_msg);
        }
      }
    }
  }

  if (reduction)
  {
    send_combat_roll_info(victim, "\tW<nDR:%d>\tn", reduction);
    send_combat_roll_info(ch, "\tR<onDR:%d>\tn", reduction);
  }

  return MAX(-1, dam - reduction);
}

#define MAX_PSN_LVL LVL_IMPL /* maximum level a poison can be */
#define MAX_PSN_HIT 15       /* maximum times a poison can hit before wearing off */
/* all weapon poison system is right now is just firing spells off our weapon
   if the weapon has that given spell-num applied to it as a poison
   i have ambitious plans in the future to completely re-work poison in our
   system, and at that time i will re-work this -zusuk */
void weapon_poison(struct char_data *ch, struct char_data *victim, struct obj_data *wielded,
                   struct obj_data *missile)
{
  /* start with the usual dummy checks */
  if (!ch)
    return;
  if (!victim)
    return;

  bool is_trelux = FALSE;

  if (GET_RACE(ch) == RACE_TRELUX)
    is_trelux = TRUE;
  else if (!wielded)
    *wielded = *missile;

  if (!wielded && !is_trelux)
    return;

  /* weapon or claws not poisoned */
  if (is_trelux && (TRLX_PSN_VAL(ch) <= 0 || TRLX_PSN_VAL(ch) >= NUM_SPELLS))
    return;
  else if (!is_trelux &&
           (wielded->weapon_poison.poison <= 0 ||
            wielded->weapon_poison.poison >= MAX_SPELLS)) /* this weapon is not poisoned */
  {
    return;
  }

  /* decrement strength and hits on weapon */
  if (is_trelux)
  {
    if (TRLX_PSN_LVL(ch) > MAX_PSN_LVL)
      TRLX_PSN_LVL(ch) = MAX_PSN_LVL;
    TRLX_PSN_LVL(ch) -= 2;
    if (TRLX_PSN_LVL(ch) <= 0)
      TRLX_PSN_LVL(ch) = 1;

    TRLX_PSN_HIT(ch)--;
    if (TRLX_PSN_HIT(ch) < 0)
      TRLX_PSN_HIT(ch) = 0;
    if (TRLX_PSN_HIT(ch) > MAX_PSN_HIT)
      TRLX_PSN_HIT(ch) = MAX_PSN_HIT;

    /* message/effect for poison wearing off of claws */
    if (TRLX_PSN_HIT(ch) <= 0)
    {
      send_to_char(ch, "The final bits of applied \tgpoison\tn wear off your claws!\r\n");
      TRLX_PSN_HIT(ch) = 0;
      TRLX_PSN_LVL(ch) = 0;
      TRLX_PSN_VAL(ch) = 0;
      return;
    }
  }
  else
  {
    if (wielded->weapon_poison.poison_level > MAX_PSN_LVL)
      wielded->weapon_poison.poison_level = MAX_PSN_LVL;
    wielded->weapon_poison.poison_level -= 2;
    if (wielded->weapon_poison.poison_level <= 0)
      wielded->weapon_poison.poison_level = 1;

    wielded->weapon_poison.poison_hits--;
    if (wielded->weapon_poison.poison_hits < 0)
      wielded->weapon_poison.poison = 0;
    if (wielded->weapon_poison.poison_hits > MAX_PSN_HIT)
      wielded->weapon_poison.poison_hits = MAX_PSN_HIT;

    /* message for poison wearing off of your weapon */
    if (wielded->weapon_poison.poison_hits <= 0)
    {
      send_to_char(ch, "The final bits of applied \tgpoison\tn wear off %s!\r\n",
                   object_short_description(wielded));
      wielded->weapon_poison.poison_hits = 0;
      wielded->weapon_poison.poison = 0;
      wielded->weapon_poison.poison_level = 0;
      return;
    }
  }

  /* for now we will not let you apply a spell that is already affecting vict */
  if (!is_trelux && affected_by_spell(victim, wielded->weapon_poison.poison))
    return;
  if (is_trelux && affected_by_spell(victim, TRLX_PSN_VAL(ch)))
    return;

  /* 20% chance to fire currently on melee weapons, %100 missiles/claws */
  /* disabled */
  // if (missile || is_trelux)
  //   ;
  // else if (rand_number(0, 5))
  //   return;

  if (is_trelux)
  {
    act("The claw's \tGpoison\tn attaches to $n.", FALSE, victim, NULL, 0, TO_ROOM);
    call_magic(ch, victim, NULL, TRLX_PSN_VAL(ch), 0, TRLX_PSN_LVL(ch), CAST_WEAPON_POISON);
  }
  else
  {
    act("The \tGpoison\tn from $p attaches to $n.", FALSE, victim, wielded, 0, TO_ROOM);
    call_magic(ch, victim, wielded, wielded->weapon_poison.poison, 0,
               wielded->weapon_poison.poison_level, CAST_WEAPON_POISON);
  }
}

/* this function will call the spell-casting ability of the
   given weapon (wpn) attacker (ch) has when attacking vict
   these are always 'violent' spells */
void weapon_spells(struct char_data *ch, struct char_data *vict, struct obj_data *wpn)
{
  int weapon_touch_spell = 0;

  /* if this is a no-magic room, we aren't going to continue */
  if (ch->in_room && ch->in_room != NOWHERE && ch->in_room < top_of_world &&
      (ROOM_FLAGGED(IN_ROOM(ch), ROOM_NOMAGIC) || ROOM_AFFECTED(ch->in_room, RAFF_ANTI_MAGIC)))
    return;
  if (vict && vict->in_room && vict->in_room != NOWHERE && vict->in_room < top_of_world &&
      (ROOM_FLAGGED(IN_ROOM(vict), ROOM_NOMAGIC) || ROOM_AFFECTED(vict->in_room, RAFF_ANTI_MAGIC)))
    return;

  int i = 0, random = -1;
  const char *buf = "$p begins to vibrate and release sparks of energy before leaping to action "
                    "with an attack of its own!";

  /* give some random messages */
  switch (dice(1, 4))
  {
  case 1:
    buf = "$p hums with power then releases its magic!";
    break;
  case 2:
    buf = "$p flashes with energy then releases its magic!";
    break;
  case 3:
    buf = "$p glows and lets off a deep sound while releasing its magic!";
    break;
  default: /* default "leaps to action" */
    break;
  }

  if (wpn && HAS_SPELLS(wpn))
  {
    for (i = 0; i < MAX_WEAPON_SPELLS; i++)
    { /* increment this weapons spells */
      if (GET_WEAPON_SPELL(wpn, i) && GET_WEAPON_SPELL_AGG(wpn, i))
      {
        if (ch->in_room != vict->in_room)
        {
          if (FIGHTING(ch) && FIGHTING(ch) == vict)
            stop_fighting(ch);
          return;
        }
        random = rand_number(1, 100);
        if (GET_WEAPON_SPELL_PCT(wpn, i) >= random)
        {
          if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
          {
          }
          else
          {
            act(buf, TRUE, ch, wpn, 0, TO_CHAR);
          }
          act(buf, ACT_CONDENSE_VALUE, ch, wpn, 0, TO_ROOM);

          if (call_magic(ch, vict, wpn, GET_WEAPON_SPELL(wpn, i), 0, GET_WEAPON_SPELL_LVL(wpn, i),
                         CAST_WEAPON_SPELL) < 0)
            return;
        }
      }
    }
  }

  if (wpn)
  {
    if (GET_WEAPON_TOUCH_SPELL(ch) != 0 && FIGHTING(ch))
    {
      weapon_touch_spell = GET_WEAPON_TOUCH_SPELL(ch);
      GET_WEAPON_TOUCH_SPELL(ch) = 0;
      send_to_char(ch, "\tW[\tDWEAPON TOUCH\tW]\tn ");
      call_magic(ch, FIGHTING(ch), 0, weapon_touch_spell, 0, CASTER_LEVEL(ch), CAST_WEAPON_SPELL);
    }

    for (i = 0; i < MAX_WEAPON_CHANNEL_SPELLS; i++)
    { /* increment this weapons spells */
      if (GET_WEAPON_CHANNEL_SPELL(wpn, i) && GET_WEAPON_CHANNEL_SPELL_AGG(wpn, i))
      {
        if (ch->in_room != vict->in_room)
        {
          if (FIGHTING(ch) && FIGHTING(ch) == vict)
            stop_fighting(ch);
          return;
        }
        random = rand_number(1, 100);
        if (GET_WEAPON_CHANNEL_SPELL_PCT(wpn, i) >= random)
        {
          GET_WEAPON_CHANNEL_SPELL_USES(wpn, i)--;
          act("Your channelled spell erupts from $p.", TRUE, ch, wpn, 0, TO_CHAR);
          act("A channelled spell erupts from $p.", TRUE, ch, wpn, 0, TO_ROOM);
          WEAPON_SPELL_PROC(ch) = TRUE;
          if (call_magic(ch, vict, wpn, GET_WEAPON_CHANNEL_SPELL(wpn, i), 0,
                         GET_WEAPON_CHANNEL_SPELL_LVL(wpn, i), CAST_WEAPON_SPELL) < 0)
          {
            WEAPON_SPELL_PROC(ch) = FALSE;
            return;
          }
          WEAPON_SPELL_PROC(ch) = FALSE;
        }
        if (GET_WEAPON_CHANNEL_SPELL_USES(wpn, i) <= 0)
        {
          send_to_char(ch, "\tMYour channelled spell '\tW%s\tn' on %s has expired.\r\n\tn",
                       spell_info[GET_WEAPON_CHANNEL_SPELL(wpn, i)].name,
                       object_short_description(wpn));
          GET_WEAPON_CHANNEL_SPELL(wpn, i) = 0;
          wpn->channel_spells[i].level = 0;
          GET_WEAPON_CHANNEL_SPELL_PCT(wpn, i) = 0;
          GET_WEAPON_CHANNEL_SPELL_AGG(wpn, i) = 0;
          GET_WEAPON_CHANNEL_SPELL_USES(wpn, i) = 0;
          continue;
        }
      }
    }
  }
}

/* if (ch) has a weapon with weapon spells on it that is
   considered non-offensive, the weapon will target (ch)
   with this spell - does not require to be in combat */
void idle_weapon_spells(struct char_data *ch)
{
  /* dummy check */
  if (!ch)
    return;

  /* if this is a no-magic room, we aren't going to continue */
  if (ch->in_room && ch->in_room != NOWHERE && ch->in_room < top_of_world &&
      (ROOM_FLAGGED(IN_ROOM(ch), ROOM_NOMAGIC) || ROOM_AFFECTED(ch->in_room, RAFF_ANTI_MAGIC)))
    return;

  int random = 0, i = 0, j = 0;
  struct obj_data *gear = NULL;
  const char *buf = "$p begins to vibrate and release sparks of energy!";
  int spellnum = -1;
  bool affected_by_spellnum = FALSE;

  /* give some random messages */
  switch (dice(1, 4))
  {
  case 1:
    buf = "$p hums with power!";
    break;
  case 2:
    buf = "$p flashes with energy!";
    break;
  case 3:
    buf = "$p glows and lets off a deep sound!";
    break;
  default: /* default "vibrate and sparks" */
    break;
  }

  /* scan through gear */
  for (i = 0; i < NUM_WEARS; i++)
  {
    if (GET_EQ(ch, i))
    {
      gear = GET_EQ(ch, i);

      /* we have an item, and does this item have spells on it? */
      if (gear && HAS_SPELLS(gear))
      {
        for (j = 0; j < MAX_WEAPON_SPELLS; j++)
        {
          if (GET_WEAPON_SPELL(gear, j) && !GET_WEAPON_SPELL_AGG(gear, j))
          {
            random = rand_number(1, 100);
            spellnum = GET_WEAPON_SPELL(gear, j);

            /* this is for redundant mass spells being reapplied since they don't match the affection spell */
            switch (spellnum)
            {
            case SPELL_MASS_FALSE_LIFE:
              affected_by_spellnum = affected_by_spell(ch, SPELL_FALSE_LIFE);
              break;
            case SPELL_MASS_CHARISMA:
              affected_by_spellnum = affected_by_spell(ch, SPELL_CHARISMA);
              break;
            case SPELL_MASS_CUNNING:
              affected_by_spellnum = affected_by_spell(ch, SPELL_CUNNING);
              break;
            case SPELL_MASS_ENDURANCE:
              affected_by_spellnum = affected_by_spell(ch, SPELL_ENDURANCE);
              break;
            case SPELL_MASS_FLY:
              affected_by_spellnum = affected_by_spell(ch, SPELL_FLY);
              break;
            case SPELL_MASS_CHARM_MONSTER:
              affected_by_spellnum = affected_by_spell(ch, SPELL_CHARM_MONSTER);
              break;
            case SPELL_MASS_INVISIBILITY:
              affected_by_spellnum = affected_by_spell(ch, SPELL_INVISIBLE);
              break;
            case SPELL_MASS_GRACE:
              affected_by_spellnum = affected_by_spell(ch, SPELL_GRACE);
              break;
            case SPELL_MASS_HASTE:
              affected_by_spellnum = affected_by_spell(ch, SPELL_HASTE);
              break;
            case SPELL_MASS_STRENGTH:
              affected_by_spellnum = affected_by_spell(ch, SPELL_STRENGTH);
              break;
            case SPELL_MASS_WISDOM:
              affected_by_spellnum = affected_by_spell(ch, SPELL_WISDOM);
              break;
            default:
              affected_by_spellnum = affected_by_spell(ch, spellnum);
              break;
            }

            if (!affected_by_spellnum && GET_WEAPON_SPELL_PCT(gear, j) >= random)
            {
              if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
              {
              }
              else
              {
                act(buf, TRUE, ch, gear, 0, TO_CHAR);
              }

              act(buf, ACT_CONDENSE_VALUE, ch, gear, 0, TO_ROOM);

              call_magic(ch, ch, NULL, spellnum, 0, GET_WEAPON_SPELL_LVL(gear, j),
                         CAST_WEAPON_SPELL);

              return;
              /* we exit here because we don't want two or more items proccing off the same tick */
            }
          }
        }
      }
    }
  }
}

/* weapon spell function for random weapon procs,
 *  modified from original source - Iyachtu */
int weapon_special(struct obj_data *wpn, struct char_data *ch, char *hit_msg)
{
  if (!wpn)
    return 0;

  extern struct index_data *obj_index;
  int (*name)(struct char_data *ch, void *me, int cmd, const char *argument);

  name = obj_index[GET_OBJ_RNUM(wpn)].func;

  if (!name)

    return 0;

  return (name)(ch, wpn, 0, hit_msg);
}

/* Return the wielded weapon based on the attack type.
 * Valid attack_type(s) are:
 *   ATTACK_TYPE_PRIMARY : Primary hand attack.
 *   ATTACK_TYPE_OFFHAND : Offhand attack.
 *   ATTACK_TYPE_RANGED  : Ranged attack
 *   ATTACK_TYPE_TWOHAND : Two-handed weapon attack.
 *   ATTACK_TYPE_PRIMARY_SNEAK : impromptu sneak attack, primary hand
 *   ATTACK_TYPE_OFFHAND_SNEAK : impromptu sneak attack, offhand  */
struct obj_data *get_wielded(struct char_data *ch, /* Wielder */
                             int attack_type)      /* Type of attack. */
{
  if (attack_type == ATTACK_TYPE_RANGED && THROWING(ch))
    return get_throwing_weapon(ch);
  if (attack_type == ATTACK_TYPE_RANGED && ch->char_specials.ranged_offhand)
    return GET_EQ(ch, WEAR_WIELD_OFFHAND);
  struct obj_data *wielded = NULL;
  /* Check the primary hand location. */
  wielded = GET_EQ(ch, WEAR_WIELD_1);

  switch (attack_type)
  {
  case ATTACK_TYPE_RANGED:
    if (!wielded) wielded = GET_EQ(ch, WEAR_WIELD_2H);
    if (!wielded) wielded = GET_EQ(ch, WEAR_WIELD_OFFHAND);
    break;
  case ATTACK_TYPE_PRIMARY:
  case ATTACK_TYPE_PRIMARY_SNEAK:
    if (!wielded)
    { // 2-hand weapon, primary hand
      wielded = GET_EQ(ch, WEAR_WIELD_2H);
    }
    break;
  case ATTACK_TYPE_OFFHAND:
  case ATTACK_TYPE_OFFHAND_SNEAK:
    if (is_using_double_weapon(ch))
    {
      wielded = GET_EQ(ch, WEAR_WIELD_2H);
    }
    else
    {
      wielded = GET_EQ(ch, WEAR_WIELD_OFFHAND);
    }
    break;
  case ATTACK_TYPE_UNARMED:
    wielded = NULL;
    break;
  case ATTACK_TYPE_TWOHAND:
    wielded = GET_EQ(ch, WEAR_WIELD_2H);
    break;
  default:
    break;
  }

  return wielded;
}

/* Shared by attack calculations and the player stats display. */
int get_attack_bonus_cap(struct char_data *ch)
{
  int cap = MAX_BAB;
  if (ch && IS_POWERFUL_BEING(ch) && FIGHTING(ch) &&
      !affected_by_spell(FIGHTING(ch), SPELL_IRONSKIN) &&
      !affected_by_spell(FIGHTING(ch), SPELL_EPIC_WARDING))
  {
    cap++;
    if (GET_LEVEL(ch) > 30)
      cap++;
    if (GET_LEVEL(ch) > 31)
      cap++;
    if (GET_LEVEL(ch) > 32)
      cap += 2;
    if (GET_LEVEL(ch) > 33)
      cap += 2;
  }
  return cap;
}

int compute_attack_bonus(struct char_data *ch,     /* Attacker */
                         struct char_data *victim, /* Defender */
                         int attack_type)
{
  return compute_attack_bonus_full(ch, victim, attack_type, false);
}

/* Calculate ch's attack bonus when attacking victim, for the type of attack given.
 * Valid attack_type(s) are:
 *   ATTACK_TYPE_PRIMARY : Primary hand attack.
 *   ATTACK_TYPE_OFFHAND : Offhand attack.
 *   ATTACK_TYPE_RANGED  : Ranged attack.
 *   ATTACK_TYPE_UNARMED : Unarmed attack.
 *   ATTACK_TYPE_TWOHAND : Two-handed weapon attack.
 *   ATTACK_TYPE_PRIMARY_SNEAK : impromptu sneak attack, primary hand
 *   ATTACK_TYPE_OFFHAND_SNEAK : impromptu sneak attack, offhand  */
int compute_attack_bonus_full(struct char_data *ch,     /* Attacker */
                              struct char_data *victim, /* Defender */
                              int attack_type,          /* Type of attack  */
                              bool display) // whether to show info on the attack bonus breakdown
{
  struct obj_data *ammo = attack_type == ATTACK_TYPE_RANGED && !ch->char_specials.ranged_touch_roll
                              ? ranged_ammunition(ch)
                              : NULL;
  int i = 0, formation_penalty = 0;
  int bonuses[NUM_BONUS_TYPES];
  int calc_bab = BAB(ch); /* Start with base attack bonus. */
  if (ch->char_specials.oracle_waves_surge_until > time(NULL)) calc_bab -= 2;
  struct obj_data *wielded = NULL;
  struct char_data *k = NULL;

  legendary_foundations_refresh(ch);

  /* redundancy necessary due to sometimes arriving here without going through
   * hit()*/
  if (attack_type == ATTACK_TYPE_UNARMED || attack_type == ATTACK_TYPE_ELDRITCH_BLAST ||
      ch->char_specials.ranged_touch_roll)
    wielded = NULL;
  else
    wielded = get_wielded(ch, attack_type);

  struct obj_data melee_profile;
  bool empty_launcher = empty_launcher_melee_profile(ch, &wielded, &melee_profile, attack_type);
  if (empty_launcher)
    calc_bab -= 8;

  /* Initialize bonuses to 0 */
  for (i = 0; i < NUM_BONUS_TYPES; i++)
    bonuses[i] = 0;

  if(attack_type!=ATTACK_TYPE_ELDRITCH_BLAST && attack_type!=ATTACK_TYPE_PSIONICS &&
      !is_evolution_attack(attack_type) && !ch->char_specials.ranged_touch_roll)
    calc_bab+=epic_destiny_bonus(ch,ED_ATTACK,0);
  calc_bab += final_batch_bonus(ch, APPLY_HITROLL);
  if (wielded && GET_WEAPON_TYPE(wielded) >= 0 && GET_WEAPON_TYPE(wielded) < NUM_WEAPON_TYPES &&
      ORACLE_HAS_BATTLE_REVELATION(ch, ORACLE_BATTLE_WEAPON_MASTERY) &&
      ch->player_specials->saved.oracle_weapon_family ==
        weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily + 1)
    calc_bab += 1;

  if (display)
  {
    send_to_char(ch, "\tC");
    draw_line(ch, 80, '-', '-');
    send_to_char(ch, "Attack Roll Breakdown\r\n");
    draw_line(ch, 80, '-', '-');
    send_to_char(ch, "\tn");
    if (ammo)
      show_ranged_attack_details(ch, victim, wielded, FALSE);
  }

  if (display)
  {
    send_to_char(ch, "%2d: %-50s\r\n", BAB(ch), "Base Attack Bonus");
  }

  if (display && empty_launcher)
    send_to_char(ch, "-8: Empty ranged weapon used in melee\r\n");

  if (is_dual_wielding(ch) && !(attack_type == ATTACK_TYPE_RANGED && THROWING(ch)))
  {
    calc_bab += dual_wielding_penalty(
        ch, (attack_type == ATTACK_TYPE_OFFHAND || attack_type == ATTACK_TYPE_OFFHAND_SNEAK ||
             (attack_type == ATTACK_TYPE_RANGED && ch->char_specials.ranged_offhand)));
    if (display)
    {
      send_to_char(ch, "%2d: %-50s\r\n",
                   dual_wielding_penalty(ch, (attack_type == ATTACK_TYPE_OFFHAND ||
                                              attack_type == ATTACK_TYPE_OFFHAND_SNEAK ||
                                              (attack_type == ATTACK_TYPE_RANGED && ch->char_specials.ranged_offhand))),
                   "Two Weapon Fighting");
    }

    /* Wilderness Warrior: Two-Weapon Focus I - reduces TWF penalty */
    int twf_bonus = get_ranger_two_weapon_focus_tohit(ch);
    if (twf_bonus > 0)
    {
      calc_bab += twf_bonus;
      if (display)
      {
        send_to_char(ch, "%2d: %-50s\r\n", twf_bonus, "Two-Weapon Focus I");
      }
    }

    /* Wilderness Warrior: Perfect WW Two-Weapon Fighting - bonus to-hit when dual wielding */
    if (has_perk(ch, PERK_RANGER_PERFECT_WW_TWO_WEAPON_FIGHTING))
    {
      calc_bab += 2;
      if (display)
      {
        send_to_char(ch, " 2: %-50s\r\n", "Perfect WW Two-Weapon Fighting");
      }
    }
  }

  /* start with our base bonus of strength (or dex with feat/ranged)
               should this have a type?  for now it doesn't... */
  switch (attack_type)
  {
  case ATTACK_TYPE_PSIONICS: /* psionic attacks */
    calc_bab += GET_INT_BONUS(ch);
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", GET_INT_BONUS(ch), "Psionic Intelligence");
    calc_bab += IS_PSI_TYPE(ch) / 5;
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", IS_PSI_TYPE(ch) / 5, "Psionic Level");
    /* FALLTHROUGH, no break please */
  case ATTACK_TYPE_OFFHAND:
  case ATTACK_TYPE_PRIMARY:
  case ATTACK_TYPE_PRIMARY_SNEAK:
  case ATTACK_TYPE_OFFHAND_SNEAK:
    if (wielded && HAS_FEAT(ch, FEAT_WEAPON_FINESSE) && is_using_light_weapon(ch, wielded) &&
        GET_DEX_BONUS(ch) > GET_STR_BONUS(ch))
    {
      calc_bab += GET_DEX_BONUS(ch); /* superior bonus is used */
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", GET_DEX_BONUS(ch), "Weapon Finesse Dex");
    }
    else if (!wielded && HAS_FEAT(ch, FEAT_WEAPON_FINESSE) && GET_DEX_BONUS(ch) > GET_STR_BONUS(ch))
    {
      /* Unarmed strikes count as light weapons, so Weapon Finesse applies to
         them for any character with the feat - no monk unarmed-strike class
         ability is required. */
      calc_bab += GET_DEX_BONUS(ch); /* superior bonus is used */
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", GET_DEX_BONUS(ch), "Weapon Finesse Dex");
    }
    else
    {
      calc_bab += GET_STR_BONUS(ch);
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", GET_STR_BONUS(ch), "Str");
    }
    break;
  case ATTACK_TYPE_ELDRITCH_BLAST:
    /* This is a just a ranged touch attack */
    calc_bab += HAS_FEAT(ch, FEAT_EPIC_ELDRITCH_MASTER) * 2;
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", HAS_FEAT(ch, FEAT_EPIC_ELDRITCH_MASTER) * 2,
                   "Eldritch Master");
    /* fall through is intentional here */
  case ATTACK_TYPE_RANGED:
    calc_bab += GET_DEX_BONUS(ch);
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", GET_DEX_BONUS(ch), "Ranged Dex");
    {
      int focus_family = wielded && is_throwing_weapon(ch, wielded)
                             ? weapon_list[GET_OBJ_VAL(wielded, 0)].weaponFamily
                             : WEAPON_FAMILY_RANGED;
      /* Thrown weapons retain their own focus family. Other ranged attacks use
     * ranged focus; generic focus checks below skip these to avoid duplication. */
      if (HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_FOCUS), focus_family))
      {
        calc_bab += 1;
        if (display)
          send_to_char(ch, " 1: %-50s\r\n", "Weapon Focus (Ranged)");
      }
      if (HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_SUPERIOR_WEAPON_FOCUS), focus_family))
      {
        calc_bab += 1;
        if (display)
          send_to_char(ch, " 1: %-50s\r\n", "Superior Weapon Focus (Ranged)");
      }
      if (HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_GREATER_WEAPON_FOCUS), focus_family))
      {
        calc_bab += 1;
        if (display)
          send_to_char(ch, " 1: %-50s\r\n", "Greater Weapon Focus (Ranged)");
      }
      if (KNOWS_DISCOVERY(ch, ALC_DISC_PRECISE_BOMBS))
      {
        calc_bab += 2;
        if (display)
          send_to_char(ch, " 2: %-50s\r\n", "Precise Bombs");
      }
      {
        int perk_precise = get_alchemist_bomb_precision_bonus(ch);
        if (perk_precise != 0)
        {
          calc_bab += perk_precise;
          if (display)
            send_to_char(ch, "%2d: %-50s\r\n", perk_precise, "Bomb Craftsman Precision");
        }
      }
      {
        int savant_bonus = get_bombardier_savant_attack_bonus(ch);
        calc_bab += savant_bonus;
        if (display && savant_bonus)
          send_to_char(ch, "%2d: %-50s\r\n", savant_bonus, "Bombardier Savant");
      }
      break;
    }
  case ATTACK_TYPE_UNARMED:
    /* Unarmed strikes count as light weapons, so Weapon Finesse applies to them
       for any character with the feat - no monk unarmed-strike class ability is
       required. */
    if (HAS_FEAT(ch, FEAT_WEAPON_FINESSE) && GET_DEX_BONUS(ch) > GET_STR_BONUS(ch))
    {
      calc_bab += GET_DEX_BONUS(ch); /* superior bonus is used */
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", GET_DEX_BONUS(ch), "Weapon Finesse Dex");
    }
    else
    {
      calc_bab += GET_STR_BONUS(ch);
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", GET_STR_BONUS(ch), "Str");
    }

    break;
  case ATTACK_TYPE_TWOHAND:
  case ATTACK_TYPE_PRIMARY_EVO_BITE:
  case ATTACK_TYPE_PRIMARY_EVO_CLAWS:
    calc_bab += GET_STR_BONUS(ch);
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", GET_STR_BONUS(ch), "Str");
    break;
  default:
    break;
  }

  /* NOTICE:  This may be something we phase out, but for basic
   function of the game to date, it is still necessary
   10/14/2014 Zusuk */
  calc_bab += GET_HITROLL(ch);
  if (wielded && (GET_OBJ_TYPE(wielded) == ITEM_WEAPON || GET_OBJ_TYPE(wielded) == ITEM_FIREWEAPON))
    calc_bab += class_rhythm_bonus(ch, APPLY_HITROLL);
  if (display && GET_HITROLL(ch))
    send_to_char(ch, "%2d: %-50s\r\n", GET_HITROLL(ch), "Hitroll");
  /******/

  if (!IS_NPC(ch))
  {
    calc_bab += GET_TEMP_ATTACK_ROLL_BONUS(ch);
    if (display && GET_TEMP_ATTACK_ROLL_BONUS(ch))
      send_to_char(ch, "%2d: %-50s\r\n", GET_TEMP_ATTACK_ROLL_BONUS(ch), "Temp Attack Roll");
    GET_TEMP_ATTACK_ROLL_BONUS(ch) = 0;
  }

  /* Circumstance bonus (stacks)*/
  switch (GET_POS(ch))
  {
  case POS_SITTING:
  case POS_RESTING:
  case POS_SLEEPING:
  case POS_STUNNED:
  case POS_INCAP:
  case POS_MORTALLYW:
  case POS_DEAD:
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Positional");
    break;
  case POS_FIGHTING:
  case POS_STANDING:
  default:
    break;
  }

  if (is_judgement_possible(ch, victim, INQ_JUDGEMENT_JUSTICE))
  {
    bonuses[judgement_bonus_type(ch)] =
        MAX(bonuses[judgement_bonus_type(ch)], get_judgement_bonus(ch, INQ_JUDGEMENT_JUSTICE));
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", get_judgement_bonus(ch, INQ_JUDGEMENT_JUSTICE),
                   "Judgement");
  }

  if (has_teamwork_feat(ch, FEAT_COORDINATED_SHOT) && attack_type == ATTACK_TYPE_RANGED)
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Coordinated Shot");
    /* Beginner's Note: Reset simple_list iterator before use to prevent
     * cross-contamination from previous iterations. Without this reset,
     * if simple_list was used elsewhere and not completed, it would
     * continue from where it left off instead of starting fresh. */
    simple_list(NULL);

    while ((k = (struct char_data *)simple_list(ch->group->members)) != NULL)
      if (is_flanked(k, victim))
      {
        bonuses[BONUS_TYPE_CIRCUMSTANCE] += 1;
        if (display)
          send_to_char(ch, " 1: %-50s\r\n", "Coordinated Shot Additional");
        break;
      }
  }

  // flanking gives a +2 bonus to hit
  if (is_flanked(ch, victim))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] += 2;
    if (display)
      send_to_char(ch, " 2: %-50s\r\n", "Flanking");
    if (has_teamwork_feat(ch, FEAT_OUTFLANK))
    {
      bonuses[BONUS_TYPE_CIRCUMSTANCE] += 2;
      if (display)
        send_to_char(ch, " 2: %-50s\r\n", "Outflank");
    }
  }

  /* Ranger Hunter's Mark: after 5 rounds, gain +2 to hit against marked target (ranged attacks) */
  if (!IS_NPC(ch) && has_perk(ch, PERK_RANGER_HUNTERS_MARK) && attack_type == ATTACK_TYPE_RANGED)
  {
    if (GET_MARK(ch) && victim && GET_MARK(ch) == victim && GET_MARK_ROUNDS(ch) >= 5)
    {
      bonuses[BONUS_TYPE_CIRCUMSTANCE] += 2;
      if (display)
        send_to_char(ch, " 2: %-50s\r\n", "Hunter's Mark");
    }
  }

  if ((get_speed(ch, false) - 10) > get_speed(victim, false))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Speed");
  }

  if (IN_ROOM(ch) != NOWHERE && ROOM_AFFECTED(IN_ROOM(ch), RAFF_SACRED_SPACE) && IS_EVIL(ch))
  {
    if (display)
      send_to_char(ch, "-1: %-50s\r\n", "Sacred Space");
    bonuses[BONUS_TYPE_SACRED] -= 1;
  }

  if (AFF_FLAGGED(ch, AFF_FATIGUED))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Fatigue");
  }
  if (AFF_FLAGGED(ch, AFF_SHAKEN))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Shaken");
  }
  if (AFF2_FLAGGED(ch, AFF2_COWERING))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 4;
    if (display)
      send_to_char(ch, "-4: %-50s\r\n", "Cowering");
  }
  if (AFF_FLAGGED(ch, AFF_DAZZLED) || (IS_NPC(ch) && ch->monster_light_sensitivity && IN_ROOM(ch)!=NOWHERE && IS_DAYLIT(IN_ROOM(ch))))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 1;
    if (display)
      send_to_char(ch, "-1: %-50s\r\n", "Dazzled");
  }
  /* Defensive Stance perk penalty */
  if (has_perk_active(ch, PERK_FIGHTER_DEFENSIVE_STANCE))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 1;
    if (display)
      send_to_char(ch, "-1: %-50s\r\n", "Defensive Stance Perk");
  }
  if (IS_FRIGHTENED(ch))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Frightened");
  }
  if (ROOM_AFFECTED(IN_ROOM(ch), RAFF_DIFFICULT_TERRAIN))
  {
    bool natural_env = OUTDOORS(ch);
    int wstride_rank = get_inquisitor_wilderness_stride_rank(ch);

    if (!has_inquisitor_wilderness_stride(ch) || (!natural_env && wstride_rank < 2))
    {
      bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 2;
      if (display)
        send_to_char(ch, "-2: %-50s\r\n", "Difficult Terrain");
    }
  }
  if (IN_ROOM(ch) != NOWHERE && ROOM_AFFECTED(IN_ROOM(ch), RAFF_SOLID_FOG))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Solid Fog");
  }

  /* Competence bonus */

  if (affected_by_spell(ch, SPELL_EFFECT_GRAND_DESTINY))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] += 4;
    if (display)
      send_to_char(ch, " 4: %-50s\r\n", "Grand Destiny");
  }

  if (HAS_REAL_FEAT(ch, FEAT_FURY_OF_THE_SMALL) && victim && GET_SIZE(ch) < GET_SIZE(victim))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Fury of the Small");
  }

  if (has_authoritative_bonus(ch))
  {
    bonuses[BONUS_TYPE_CIRCUMSTANCE] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Authoritative");
    if (IS_GOBLINOID(ch))
    {
      bonuses[BONUS_TYPE_CIRCUMSTANCE] += 1;
      if (display)
        send_to_char(ch, " 1: %-50s\r\n", "Authoritative Goblinoid");
    }
  }

  // Luck bonus

  if (affected_by_spell(ch, AFFECT_PRESCIENCE))
  {
    bonuses[BONUS_TYPE_LUCK] += 2;
    if (display)
      send_to_char(ch, " 2: %-50s\r\n", "Prescience");
  }
  if (affected_by_spell(ch, AFFECT_PRESCIENCE_DEBUFF))
  {
    bonuses[BONUS_TYPE_LUCK] -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Prescience Debuff");
  }

  if (HAS_FEAT(ch, FEAT_BG_GLADIATOR) && GET_CLAN(ch) > 0 &&
      are_clans_allied(GET_CLAN(ch), zone_table[world[IN_ROOM(ch)].zone].faction))
  {
    if (display)
      send_to_char(ch, "+1: %-50s\r\n", "Gladiator in Allied Area");
    bonuses[BONUS_TYPE_MORALE] += 1;
  }

  if (HAS_FEAT(ch, FEAT_BG_SAILOR) && IN_WATER(ch))
  {
    if (display)
      send_to_char(ch, "+1: %-50s\r\n", "Sailor In/Near Water");
    bonuses[BONUS_TYPE_MORALE] += 1;
  }

  if (is_grouped_with_soldier(ch))
  {
    if (display)
      send_to_char(ch, "+1: %-50s\r\n", "Soldiers Grouped Together");
    bonuses[BONUS_TYPE_MORALE] += 1;
  }

  /* Inquisitor Telepathic Bond: +1 attack if party member has it */
  if (!IS_NPC(ch))
  {
    int tele_bonus = get_inquisitor_telepathic_bond_bonus(ch);
    if (tele_bonus > 0)
    {
      bonuses[BONUS_TYPE_MORALE] += tele_bonus;
      if (display)
        send_to_char(ch, " 1: %-50s\r\n", "Telepathic Bond");
    }
  }

  if (has_sage_mob_bonus(ch))
  {
    if (display)
      send_to_char(ch, "+1: %-50s\r\n", "Sage Mob Research Bonus");
    bonuses[BONUS_TYPE_INSIGHT] += 1;
  }

  /* Enhancement bonus */
  if (wielded)
  {
    bonuses[BONUS_TYPE_ENHANCEMENT] =
        MAX(bonuses[BONUS_TYPE_ENHANCEMENT], GET_ENHANCEMENT_BONUS(wielded));
    // greater magic weapon
    if (affected_by_spell(ch, SPELL_GREATER_MAGIC_WEAPON))
    {
      bonuses[BONUS_TYPE_ENHANCEMENT] =
          MAX(bonuses[BONUS_TYPE_ENHANCEMENT],
              get_char_affect_modifier(ch, SPELL_GREATER_MAGIC_WEAPON, APPLY_SPECIAL));
    }
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", bonuses[BONUS_TYPE_ENHANCEMENT], "Weapon Enhancement");
    bonuses[BONUS_TYPE_ENHANCEMENT] -= get_defending_weapon_bonus(ch, true);
    if (get_defending_weapon_bonus(ch, true) > 0)
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", get_defending_weapon_bonus(ch, true),
                     "Dancing Weapon Enhancement");
  }
  else if (affected_by_spell(ch, SPELL_GREATER_MAGIC_WEAPON))
  { // greater magic weapon works on unarmed strikes
    bonuses[BONUS_TYPE_ENHANCEMENT] =
        MAX(bonuses[BONUS_TYPE_ENHANCEMENT],
            get_char_affect_modifier(ch, SPELL_GREATER_MAGIC_WEAPON, APPLY_SPECIAL));
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", bonuses[BONUS_TYPE_ENHANCEMENT], "Unarmed Enhancement");
  }

  /* ranged includes arrow, what a hack */ /* why is that a hack again? */
  if (ammo)
  {
    int ammo_contribution = MAX(0, GET_ENHANCEMENT_BONUS(ammo) - bonuses[BONUS_TYPE_ENHANCEMENT]);
    bonuses[BONUS_TYPE_ENHANCEMENT] =
        MAX(bonuses[BONUS_TYPE_ENHANCEMENT], GET_ENHANCEMENT_BONUS(ammo));
    if (display && GET_ENHANCEMENT_BONUS(ammo) > 0)
      send_to_char(ch, "%2d: %-50s\r\n", ammo_contribution, "Ammo Enhancement (additional)");
    if (GET_OBJ_VAL(ammo, 0) == AMMO_TYPE_ARROW)
    {
      calc_bab += HAS_FEAT(ch, FEAT_ENHANCE_ARROW_MAGIC);
      if (display && HAS_FEAT(ch, FEAT_ENHANCE_ARROW_MAGIC))
        send_to_char(ch, "%2d: %-50s\r\n", HAS_FEAT(ch, FEAT_ENHANCE_ARROW_MAGIC),
                     "Enhance Arrow (stacks with ammo)");
    }
  }
  if (IS_WILDSHAPED(ch) || IS_MORPHED(ch))
  {
    bonuses[BONUS_TYPE_ENHANCEMENT] =
        MAX(bonuses[BONUS_TYPE_ENHANCEMENT], HAS_FEAT(ch, FEAT_NATURAL_ATTACK) / 2);
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", bonuses[BONUS_TYPE_ENHANCEMENT],
                   "Natural Attack Enhancement Mod (Overrides Other Enhancement Mod)");
  }
  /* monk glove */
  if (MONK_TYPE(ch) && is_bare_handed(ch) && GET_EQ(ch, WEAR_HANDS) &&
      GET_OBJ_VAL(GET_EQ(ch, WEAR_HANDS), 0))
  {
    bonuses[BONUS_TYPE_ENHANCEMENT] = GET_OBJ_VAL(GET_EQ(ch, WEAR_HANDS), 0);
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", bonuses[BONUS_TYPE_ENHANCEMENT],
                   "Monk Glove Enhancement Mod (Overrides Other Enhancement Mod)");
  }
  /**/

  if (HAS_FEAT(ch, FEAT_FAVOR_OF_DARKNESS))
  {
    bonuses[BONUS_TYPE_ENHANCEMENT] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Favor of Darkness");
  }

  /* Insight bonus  */
  if (HAS_FEAT(ch, FEAT_MASTER_OF_THE_MIND))
  {
    bonuses[BONUS_TYPE_INSIGHT] =
        MIN((affected_by_spell(ch, PSIONIC_ABILITY_PSIONIC_FOCUS) ? 10 : 5), GET_INT_BONUS(ch));
    if (display)
      send_to_char(
          ch, "%2d: %-50s\r\n",
          MIN((affected_by_spell(ch, PSIONIC_ABILITY_PSIONIC_FOCUS) ? 10 : 5), GET_INT_BONUS(ch)),
          "Master of the Mind");
  }

  if (has_one_thought(ch))
  {
    bonuses[BONUS_TYPE_INSIGHT] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "One Thought");
  }

  /* Luck bonus */

  /* Morale bonus */
  if (affected_by_spell(ch, SKILL_SURPRISE_ACCURACY))
  {
    bonuses[BONUS_TYPE_MORALE] += CLASS_LEVEL(ch, CLASS_BERSERKER) / 4 + 1;
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", CLASS_LEVEL(ch, CLASS_BERSERKER) / 4 + 1,
                   "Surprise Accuracy");
  }

  if (affected_by_spell(ch, SPELL_TACTICAL_ACUMEN) && FIGHTING(ch) &&
      (is_flanked(ch, victim) || !CAN_SEE(FIGHTING(ch), ch)))
  {
    bonuses[BONUS_TYPE_MORALE] +=
        get_char_affect_modifier(ch, SPELL_TACTICAL_ACUMEN, APPLY_SPECIAL);
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n",
                   get_char_affect_modifier(ch, SPELL_TACTICAL_ACUMEN, APPLY_SPECIAL),
                   "Tactical Acumen");
  }

  if (affected_by_aura_of_sin(ch) || affected_by_aura_of_faith(ch))
  {
    bonuses[BONUS_TYPE_MORALE] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Aura of Sin/Faith");
  }

  if (affected_by_spell(ch, AFFECT_RALLYING_CRY))
  {
    bonuses[BONUS_TYPE_MORALE] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Rallying Cry");
  }

  if (HAS_REAL_FEAT(ch, FEAT_DRAGONBORN_FURY) && (GET_HIT(ch) * 2) < GET_MAX_HIT(ch))
  {
    bonuses[BONUS_TYPE_MORALE] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Dragonborn Fury");
  }

  if (ch && victim && HAS_REAL_FEAT(ch, FEAT_BLOODHUNT) &&
      (GET_HIT(victim) * 2) < GET_MAX_HIT(victim))
  {
    bonuses[BONUS_TYPE_MORALE] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Bloodhunt");
  }

  // Dragon champion level 3 abil: +1 hitroll +2 damage
  if (HAS_DRAGON_BOND_ABIL(ch, 3, DRAGON_BOND_CHAMPION) && is_riding_dragon_mount(ch))
  {
    bonuses[BONUS_TYPE_MORALE] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Dragon Champion");
  }
  // dragon rider united we stand: dragon portion
  if (IS_NPC(ch) && is_dragon_rider_mount(ch) && RIDDEN_BY(ch) &&
      is_riding_dragon_mount(RIDDEN_BY(ch)) && HAS_FEAT(RIDDEN_BY(ch), FEAT_UNITED_WE_STAND))
  {
    bonuses[BONUS_TYPE_MORALE] += 2;
    if (display)
      send_to_char(ch, " 2: %-50s\r\n", "United We Stand");
  }
  // dragon rider united we stand: player portion
  if (!IS_NPC(ch) && is_riding_dragon_mount(ch) && HAS_FEAT(ch, FEAT_UNITED_WE_STAND))
  {
    bonuses[BONUS_TYPE_MORALE] += 2;
    if (display)
      send_to_char(ch, " 2: %-50s\r\n", "United We Stand");
  }

  if (AFF_FLAGGED(ch, AFF_SICKENED))
  {
    bonuses[BONUS_TYPE_UNDEFINED] -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Sickened");
  }

  /* masterwork bonus */
  // only if the weapon doesn't already have a magical enhancement
  if (wielded && OBJ_FLAGGED(wielded, ITEM_MASTERWORK) && (bonuses[BONUS_TYPE_ENHANCEMENT] <= 0))
  {
    bonuses[BONUS_TYPE_ENHANCEMENT] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Masterwork Weapon");
  }

  /* Profane bonus */

  /* Racial bonus */
#if !defined(CAMPAIGN_DL) && !defined(CAMPAIGN_FR)
  if (GET_RACE(ch) == RACE_TRELUX)
  {
    bonuses[BONUS_TYPE_RACIAL] += 4;
    if (display)
      send_to_char(ch, " 4: %-50s\r\n", "Trelux");
  }
#endif
  /* light blindness - dayblind, underdark/underworld penalties */
  if (IN_ROOM(ch)!=NOWHERE && IS_DAYLIT(IN_ROOM(ch)) && ((!IS_NPC(ch) && HAS_FEAT(ch, FEAT_LIGHT_BLINDNESS)) || (IS_NPC(ch) && ch->monster_light_blindness)))
  {
    bonuses[BONUS_TYPE_RACIAL] -= 1;
    if (display)
      send_to_char(ch, "-1: %-50s\r\n", "Light Blindness");
  }

  /* Size bonus */
  bonuses[BONUS_TYPE_SIZE] = MAX(bonuses[BONUS_TYPE_SIZE], size_modifiers_inverse[GET_SIZE(ch)]);
  if (display && MAX(bonuses[BONUS_TYPE_SIZE], size_modifiers_inverse[GET_SIZE(ch)]))
    send_to_char(ch, "%2d: %-50s\r\n",
                 MAX(bonuses[BONUS_TYPE_SIZE], size_modifiers_inverse[GET_SIZE(ch)]), "Size");

  /* Unnamed / Undefined (stacks) */

  /*unnamed penalties*/
  if (AFF_FLAGGED(ch, AFF_GRAPPLED) || AFF_FLAGGED(ch, AFF_ENTANGLED))
  {
    bonuses[BONUS_TYPE_UNDEFINED] -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Entangled/Grappled");
  }
  /* Modify this to store a player-chosen number for power attack and expertise */
  if (AFF_FLAGGED(ch, AFF_POWER_ATTACK) || AFF_FLAGGED(ch, AFF_EXPERTISE))
  {
    int penalty = COMBAT_MODE_VALUE(ch);

    /* Power Attack Training perk reduces penalty by 1 (from -2 to -1) */
    if (AFF_FLAGGED(ch, AFF_POWER_ATTACK) && has_perk(ch, PERK_FIGHTER_POWER_ATTACK_TRAINING))
    {
      penalty -= 1;
      if (penalty < 1)
        penalty = 1;
    }

    bonuses[BONUS_TYPE_UNDEFINED] -= penalty;
    if (display)
      send_to_char(ch, "-%2d: %-50s\r\n", penalty, "Power Attack/Expertise/Deadly Aim");
  }
  if (attack_type == ATTACK_TYPE_RANGED || attack_type == ATTACK_TYPE_PSIONICS ||
      attack_type == ATTACK_TYPE_ELDRITCH_BLAST)
    bonuses[BONUS_TYPE_UNDEFINED] -= deadly_aim_step(ch);

  /* spellbattle */
  if (char_has_mud_event(ch, eSPELLBATTLE) && SPELLBATTLE(ch) > 0)
  {
    bonuses[BONUS_TYPE_UNDEFINED] -= SPELLBATTLE(ch);
    if (display)
      send_to_char(ch, "-%2d: %-50s\r\n", SPELLBATTLE(ch), "SpellBattle");
  }

  /*****/

  /*unnamed bonuses*/

  if (HAS_FEAT(ch, FEAT_WEAPON_EXPERT) && wielded)
  {
    bonuses[BONUS_TYPE_UNDEFINED]++;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Weapon Expert");
  }

  if (attack_type != ATTACK_TYPE_RANGED && attack_type != ATTACK_TYPE_ELDRITCH_BLAST &&
      HAS_FEAT(ch, FEAT_WEAPON_FOCUS))
  {
    if (wielded)
    {
      /* weapon focus - wielded */
      if (HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_FOCUS),
                          weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily))
      {
        bonuses[BONUS_TYPE_UNDEFINED] += 1;
        if (display)
          send_to_char(ch, " 1: %-50s\r\n", "Weapon Focus");
        /* superior weapon focus - wielded */
        if (HAS_FEAT(ch, FEAT_WEAPON_OF_CHOICE) && HAS_FEAT(ch, FEAT_SUPERIOR_WEAPON_FOCUS))
        {
          bonuses[BONUS_TYPE_UNDEFINED] += 1;
          if (display)
            send_to_char(ch, " 1: %-50s\r\n", "Superior Weapon Focus");
        }
      }
      /* weapon focus - unarmed */
    }
    else if (HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_FOCUS),
                             weapon_list[WEAPON_TYPE_UNARMED].weaponFamily))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += 1;
      if (display)
        send_to_char(ch, " 1: %-50s\r\n", "Weapon Focus");
      /* superior weapon focus - unarmed */
      if (HAS_FEAT(ch, FEAT_WEAPON_OF_CHOICE) && HAS_FEAT(ch, FEAT_SUPERIOR_WEAPON_FOCUS))
      {
        bonuses[BONUS_TYPE_UNDEFINED] += 1;
        if (display)
          send_to_char(ch, " 1: %-50s\r\n", "Superior Weapon Focus");
      }
    }
  }

  /* greater weapon focus */
  if (attack_type != ATTACK_TYPE_RANGED && attack_type != ATTACK_TYPE_ELDRITCH_BLAST &&
      HAS_FEAT(ch, FEAT_GREATER_WEAPON_FOCUS))
  {
    if (wielded)
    {
      if (HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_WEAPON_FOCUS),
                          weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily))
      {
        if (display)
          send_to_char(ch, " 1: %-50s\r\n", "Greater Weapon Focus");
        bonuses[BONUS_TYPE_UNDEFINED] += 1;
      }
    }
    else if (HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_GREATER_WEAPON_FOCUS),
                             weapon_list[WEAPON_TYPE_UNARMED].weaponFamily))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += 1;
      if (display)
        send_to_char(ch, " 1: %-50s\r\n", "Greater Weapon Focus");
    }
  }

  bonuses[BONUS_TYPE_INSIGHT] = MAX(bonuses[BONUS_TYPE_INSIGHT],
                                    bloodline_affect_bonus(ch, AFFECT_TOUCH_OF_DESTINY));

  /* epic weapon specialization */
  if (HAS_FEAT(ch, FEAT_EPIC_WEAPON_SPECIALIZATION))
  {
    if (wielded)
    {
      if (HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_EPIC_WEAPON_SPECIALIZATION),
                          weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily))
      {
        bonuses[BONUS_TYPE_UNDEFINED] += 3;
        if (display)
          send_to_char(ch, " 3: %-50s\r\n", "Epic Weapon Specialization");
      }
    }
    else if (HAS_COMBAT_FEAT(ch, feat_to_cfeat(FEAT_EPIC_WEAPON_SPECIALIZATION),
                             weapon_list[WEAPON_TYPE_UNARMED].weaponFamily))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += 3;
      if (display)
        send_to_char(ch, " 3: %-50s\r\n", "Epic Weapon Specialization");
    }
  }

  // double weapon focus
  if (HAS_FEAT(ch, FEAT_DOUBLE_WEAPON_FOCUS) && is_using_double_weapon(ch))
  {
    bonuses[BONUS_TYPE_UNDEFINED] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Double Weapon Focus");
  }

  if (victim)
  {
    /* blind fighting */
    if (!CAN_SEE(victim, ch) && !HAS_FEAT(victim, FEAT_BLIND_FIGHT))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += 4;
      if (display)
        send_to_char(ch, " 4: %-50s\r\n", "Blind Fight");
    }

    if (AFF_FLAGGED(ch, AFF_BLINKING) && !can_see_invisible_creatures(victim))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += 2;
      if (display)
        send_to_char(ch, " 2: %-50s\r\n", "Blink vs. No See Invis");
    }

    /* Point-Blank Shot is a 30-foot ranged bonus, not a melee feat tax. */
    if ((attack_type == ATTACK_TYPE_RANGED || attack_type == ATTACK_TYPE_PSIONICS ||
         attack_type == ATTACK_TYPE_ELDRITCH_BLAST) &&
        point_blank_shot_bonus(ch, victim))
    {
      bonuses[BONUS_TYPE_UNDEFINED]++;
      if (display)
        send_to_char(ch, " 1: %-50s\r\n", "Point Blank Shot");
    }
  }

  if (ch && victim)
  {
    // add charisma bonus for a valid smite situation
    if (affected_by_spell(ch, SKILL_SMITE_EVIL) && smite_evil_target_type(victim))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += GET_CHA_BONUS(victim);
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", GET_CHA_BONUS(victim), "Smite Evil");
    }
    if (affected_by_spell(ch, SKILL_SMITE_GOOD) && smite_good_target_type(victim))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += GET_CHA_BONUS(victim);
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", GET_CHA_BONUS(victim), "Smite Good");
    }

    // smite gives a +4 bonus to ac against their current target.  We'll just translate into a -4 to hit for the opponent
    if (affected_by_spell(victim, SKILL_SMITE_EVIL) && smite_evil_target_type(ch))
    {
      bonuses[BONUS_TYPE_UNDEFINED] -= 4;
      if (display)
        send_to_char(ch, "-4: %-50s\r\n", "Smite Evil Target");
    }
    if (affected_by_spell(victim, SKILL_SMITE_GOOD) && smite_good_target_type(ch))
    {
      bonuses[BONUS_TYPE_UNDEFINED] -= 4;
      if (display)
        send_to_char(ch, "-4: %-50s\r\n", "Smite Good Target");
    }

    /* Bard Spellsinger: Aria of Stasis - -2 to hit enemies attacking protected allies */
    if (!IS_NPC(victim) && GROUP(victim) != NULL)
    {
      struct char_data *tch = NULL;
      simple_list(NULL); /* Reset iterator */
      while ((tch = (struct char_data *)simple_list(GROUP(victim)->members)) != NULL)
      {
        if (tch != victim && IN_ROOM(tch) == IN_ROOM(victim) && !IS_NPC(tch) &&
            CLASS_LEVEL(tch, CLASS_BARD) > 0 && has_bard_aria_of_stasis(tch))
        {
          bonuses[BONUS_TYPE_UNDEFINED] -= 2;
          if (display)
            send_to_char(ch, "-2: %-50s\r\n", "Aria of Stasis (enemy penalty)");
          break; /* Only one Aria penalty */
        }
      }
    }
  }

  // Assassin stuff
  bonuses[BONUS_TYPE_UNDEFINED] += GET_MARK_HIT_BONUS(ch);
  if (display && GET_MARK_HIT_BONUS(ch))
    send_to_char(ch, "%2d: %-50s\r\n", GET_MARK_HIT_BONUS(ch), "Assassin's Mark");
  GET_MARK_HIT_BONUS(ch) = 0;

  /* EPIC PROWESS feat stacks, +1 for each time the feat is taken. */
  if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_EPIC_PROWESS))
  {
    bonuses[BONUS_TYPE_UNDEFINED] += HAS_FEAT(ch, FEAT_EPIC_PROWESS);
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n", HAS_FEAT(ch, FEAT_EPIC_PROWESS), "Epic Prowess");
  }

  if (victim)
  {
    if (HAS_FEAT(ch, FEAT_ALIGNED_ATTACK_GOOD) && IS_GOOD(victim))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += 1;
      if (display)
        send_to_char(ch, " 1: %-50s\r\n", "Aligned Attack (Good)");
    }
    else if (HAS_FEAT(ch, FEAT_ALIGNED_ATTACK_EVIL) && IS_EVIL(victim))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += 1;
      if (display)
        send_to_char(ch, " 1: %-50s\r\n", "Aligned Attack (Evil)");
    }
    else if (HAS_FEAT(ch, FEAT_ALIGNED_ATTACK_CHAOS) && IS_CHAOTIC(victim))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += 1;
      if (display)
        send_to_char(ch, " 1: %-50s\r\n", "Aligned Attack (Chaos)");
    }
    else if (HAS_FEAT(ch, FEAT_ALIGNED_ATTACK_LAW) && IS_LAWFUL(victim))
    {
      bonuses[BONUS_TYPE_UNDEFINED] += 1;
      if (display)
        send_to_char(ch, " 1: %-50s\r\n", "Aligned Attack (Law)");
    }

    /* Blackguard: Brutal Oath - to-hit bonus vs favored foe */
    if (!IS_NPC(ch))
    {
      int bo_hit = get_blackguard_brutal_oath_bonus(ch, victim);
      if (bo_hit > 0)
      {
        bonuses[BONUS_TYPE_UNDEFINED] += bo_hit;
        if (display)
          send_to_char(ch, "%2d: %-50s\r\n", bo_hit, "Brutal Oath (to-hit)");
      }
    }

    /* Blackguard: Shackles of Awe - attack penalty to feared enemies in blackguard's aura */
    int shackles_penalty = get_shackles_of_awe_attack_penalty(ch, victim);
    if (shackles_penalty < 0)
    {
      bonuses[BONUS_TYPE_UNDEFINED] += shackles_penalty;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", shackles_penalty, "Shackles of Awe (victim feared)");
    }
  }

  /* paladin's divine bond, maximum of 6 hitroll: 1 + level / 3 (past level 5) */
  if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_DIVINE_BOND))
  {
    bonuses[BONUS_TYPE_UNDEFINED] += MIN(6, 1 + MAX(0, (CLASS_LEVEL(ch, CLASS_PALADIN) - 5) / 3));
    if (display)
      send_to_char(ch, "%2d: %-50s\r\n",
                   MIN(6, 1 + MAX(0, (CLASS_LEVEL(ch, CLASS_PALADIN) - 5) / 3)), "Divine Bond");
  }

  /* temporary filler for ki-strike until we get it working right */
  if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_KI_STRIKE))
  {
    bonuses[BONUS_TYPE_UNDEFINED] += HAS_FEAT(ch, FEAT_KI_STRIKE);
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Ki Strike");
  }

  /* favored enemy - Needs work */
  if (victim && victim != ch && !IS_NPC(ch) && HAS_FEAT(ch, FEAT_FAVORED_ENEMY))
  {
    // checking if we have humanoid favored enemies for PC victims
    if (!IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, RACE_TYPE_HUMANOID))
    {
      bonuses[BONUS_TYPE_MORALE] += CLASS_LEVEL(ch, CLASS_RANGER) / 3 + 2;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", CLASS_LEVEL(ch, CLASS_RANGER) / 3 + 2, "Favored Enemy");
      if (HAS_FEAT(ch, FEAT_EPIC_FAVORED_ENEMY))
      {
        bonuses[BONUS_TYPE_MORALE] += 6;
        if (display)
          send_to_char(ch, " 6: %-50s\r\n", "Epic Favored Enemy");
      }
    }
    else if (IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, GET_RACE(victim)))
    {
      bonuses[BONUS_TYPE_MORALE] += CLASS_LEVEL(ch, CLASS_RANGER) / 3 + 2;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", CLASS_LEVEL(ch, CLASS_RANGER) / 3 + 2, "Favored Enemy");
      if (HAS_FEAT(ch, FEAT_EPIC_FAVORED_ENEMY))
      {
        bonuses[BONUS_TYPE_MORALE] += 6;
        if (display)
          send_to_char(ch, " 6: %-50s\r\n", "Epic Favored Enemy");
      }
    }

    /* Wilderness Warrior: Favored Enemy Slayer and Apex Predator to-hit bonuses */
    if ((!IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, RACE_TYPE_HUMANOID)) ||
        (IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, GET_RACE(victim))))
    {
      if (has_perk(ch, PERK_RANGER_FAVORED_ENEMY_SLAYER))
      {
        bonuses[BONUS_TYPE_UNDEFINED] += 2;
        if (display)
          send_to_char(ch, " 2: %-50s\r\n", "Favored Enemy Slayer");
      }
      if (has_perk(ch, PERK_RANGER_APEX_PREDATOR))
      {
        bonuses[BONUS_TYPE_UNDEFINED] += 5;
        if (display)
          send_to_char(ch, " 5: %-50s\r\n", "Apex Predator");
      }
    }
  }

  if (HAS_FEAT(ch, FEAT_DRACONIC_DEVOTION) && is_grouped_with_dragon(ch))
  {
    bonuses[BONUS_TYPE_MORALE] += 2;
    if (display)
      send_to_char(ch, " 2: %-50s\r\n", "Draconic Devotion Mod");
  }

  /* if the victim is using 'come and get me' then they will be vulnerable */
  if (victim && affected_by_spell(victim, SKILL_COME_AND_GET_ME))
  {
    bonuses[BONUS_TYPE_UNDEFINED] += 4;
    if (display)
      send_to_char(ch, " 4: %-50s\r\n", "Come and Get me");
  }

  /* end bonuses */

  if (char_has_mud_event(ch, eHOLYJAVELIN))
  {
    calc_bab -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Holy Javelin Mod");
  }

  /*  Check armor/weapon proficiency
   *  If not proficient with weapon, -4 penalty applies. */
  if (wielded)
  {
    if (!is_proficient_with_weapon(ch, GET_WEAPON_TYPE(wielded)))
    {
      if (DEBUGMODE)
      {
        send_to_char(ch, "NOT PROFICIENT\r\n");
      }
      calc_bab -= 4;
      if (display)
        send_to_char(ch, "-4: %-50s\r\n", "Not Proficient with Weapon");
    }
  }

  /* Add armor prof here: If not proficient with worn armor, armor check
   * penalty applies to attack roll. */
  if (!is_proficient_with_armor(ch))
  {
    if (DEBUGMODE)
    {
      send_to_char(ch, "NOT PROFICIENT\r\n");
    }
    calc_bab -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Not Proficient with Armor");
  }

  // -2 penalty if wielding a large weapon in one hand
  // through the monkey grip and powerful build feats
  if (wielded && wielded != GET_EQ(ch, WEAR_WIELD_2H) && wield_size_difference(ch, wielded) > 0 &&
      hands_needed_full(ch, wielded, FALSE) != 0)
  {
    calc_bab -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Oversized Weapon");
  }

  if (victim && AFF_FLAGGED(victim, AFF_POISON))
  {
    calc_bab -= 2;
    if (display)
      send_to_char(ch, "-2: %-50s\r\n", "Target Poisoned");
  }

  if (wielded)
  {
    calc_bab += wielded->tinker_bonus;
    if (display && wielded->tinker_bonus > 0)
      send_to_char(ch, "%2d: %-50s\r\n", wielded->tinker_bonus, "Tinkered Weapon");
  }

  // vampire bonuses / penalties for feeding
  calc_bab += vampire_last_feeding_adjustment(ch);
  if (display && vampire_last_feeding_adjustment(ch))
  {
    if (vampire_last_feeding_adjustment(ch) > 0)
      send_to_char(ch, "%2d: %-50s\r\n", vampire_last_feeding_adjustment(ch),
                   "Vampire Recent Feeding");
    else
      send_to_char(ch, "%2d: %-50s\r\n", vampire_last_feeding_adjustment(ch),
                   "Vampire Blood Starved");
  }
  if (DEBUGMODE)
  {
    if (vampire_last_feeding_adjustment(ch) > 0)
      send_to_char(ch, "VAMPIRE RECENT FEEDING\r\n");
    else
      send_to_char(ch, "VAMPIRE BLOOD STARVED\r\n");
  }

  calc_bab -= get_char_affect_modifier(ch, AFFECT_LEVEL_DRAIN, APPLY_SPECIAL);
  if (display && get_char_affect_modifier(ch, AFFECT_LEVEL_DRAIN, APPLY_SPECIAL))
    send_to_char(ch, "-%2d: %-50s\r\n",
                 get_char_affect_modifier(ch, AFFECT_LEVEL_DRAIN, APPLY_SPECIAL), "Level Drain");

  /* Warrior weapon accuracy perks apply to ranged weapons too. */
  if (!IS_NPC(ch))
  {
    int perk_bonus = attack_type == ATTACK_TYPE_RANGED
                         ? get_warrior_weapon_bonus(ch, PERK_EFFECT_WEAPON_TOHIT)
                         : get_perk_weapon_tohit_bonus(ch, wielded);
    if (perk_bonus != 0)
    {
      bonuses[BONUS_TYPE_UNDEFINED] += perk_bonus;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", perk_bonus, "Perk Weapon To-Hit Bonus");
    }
  }

  /* Add ranger ranged perk bonuses - only for ranged attacks */
  if (!IS_NPC(ch) && attack_type == ATTACK_TYPE_RANGED)
  {
    int ranger_ranged_bonus = get_ranger_ranged_tohit_bonus(ch, wielded);
    if (ranger_ranged_bonus != 0)
    {
      bonuses[BONUS_TYPE_UNDEFINED] += ranger_ranged_bonus;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", ranger_ranged_bonus, "Ranger Ranged To-Hit");
    }
  }

  /* Pack Tactics - ranger and companion attacking same target */
  if (victim && ch->master && !IS_NPC(ch->master))
  {
    /* Companion attacking - check if master is also fighting same target */
    if (FIGHTING(ch->master) == victim)
    {
      int pack_bonus = get_pack_tactics_bonus(ch, ch->master, victim);
      if (pack_bonus > 0)
      {
        bonuses[BONUS_TYPE_UNDEFINED] += pack_bonus;
        if (display)
          send_to_char(ch, "%2d: %-50s\r\n", pack_bonus, "Pack Tactics");
      }
    }
  }
  else if (!IS_NPC(ch) && victim)
  {
    /* Ranger attacking - check if any follower/companion is fighting same target */
    struct follow_type *f;
    for (f = ch->followers; f; f = f->next)
    {
      if (IS_NPC(f->follower) && AFF_FLAGGED(f->follower, AFF_CHARM) &&
          MOB_FLAGGED(f->follower, MOB_C_ANIMAL) && FIGHTING(f->follower) == victim)
      {
        int pack_bonus = get_pack_tactics_bonus(ch, ch, victim);
        if (pack_bonus > 0)
        {
          bonuses[BONUS_TYPE_UNDEFINED] += pack_bonus;
          if (display)
            send_to_char(ch, "%2d: %-50s\r\n", pack_bonus, "Pack Tactics");
          break; /* Only apply once */
        }
      }
    }
  }

  /* Summoner's Bond: +1 to-hit while fighting alongside a summoned creature */
  if (!IS_NPC(ch) && victim && has_summoner_summoners_bond(ch))
  {
    struct follow_type *f;
    for (f = ch->followers; f; f = f->next)
    {
      if (IS_NPC(f->follower) && AFF_FLAGGED(f->follower, AFF_CHARM) &&
          is_summon_creature_mob(GET_MOB_VNUM(f->follower)) && FIGHTING(f->follower) == victim)
      {
        bonuses[BONUS_TYPE_UNDEFINED] += 1;
        if (display)
          send_to_char(ch, "%2d: %-50s\r\n", 1, "Summoner's Bond");
        break;
      }
    }
  }

  /* Monk weapon attack bonus - One With Wood and Stone perk */
  if (wielded && !IS_NPC(ch))
  {
    int monk_weapon_bonus = get_monk_weapon_attack_bonus(ch, wielded);
    if (monk_weapon_bonus > 0)
    {
      bonuses[BONUS_TYPE_UNDEFINED] += monk_weapon_bonus;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", monk_weapon_bonus, "Monk Weapon Attack Bonus");
    }
  }

  /* Druid wild shape attack bonus - Nature's Warrior perks */
  if (!IS_NPC(ch) && IS_WILDSHAPED(ch))
  {
    int druid_wildshape_bonus = get_druid_wild_shape_attack_bonus(ch);
    if (druid_wildshape_bonus > 0)
    {
      bonuses[BONUS_TYPE_UNDEFINED] += druid_wildshape_bonus;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", druid_wildshape_bonus, "Wild Shape Enhancement");
    }

    /* Elemental Wild Shape bonus */
    int druid_elemental_bonus = get_druid_elemental_attack_bonus(ch);
    if (druid_elemental_bonus > 0)
    {
      bonuses[BONUS_TYPE_UNDEFINED] += druid_elemental_bonus;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", druid_elemental_bonus, "Elemental Wild Shape");
    }
  }

  /* Monk Power Strike penalty (unarmed or monk weapon) */
  if (!IS_NPC(ch) && (attack_type == ATTACK_TYPE_UNARMED || (wielded && is_monk_weapon(wielded))))
  {
    int power_strike_penalty = get_monk_power_strike_penalty(ch);
    if (power_strike_penalty < 0)
    {
      bonuses[BONUS_TYPE_UNDEFINED] += power_strike_penalty;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", power_strike_penalty, "Power Strike Penalty");
    }
  }

  /* Bard Swashbuckler: Supreme Style - +2 to-hit (Tier 4 Capstone) */
  if (wielded && !IS_NPC(ch) && attack_type != ATTACK_TYPE_RANGED)
  {
    int supreme_style_bonus = get_bard_supreme_style_tohit_bonus(ch);
    if (supreme_style_bonus > 0)
    {
      bonuses[BONUS_TYPE_CIRCUMSTANCE] += supreme_style_bonus;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", supreme_style_bonus, "Supreme Style To-Hit");
    }
  }

  /* Inquisitor Studied Target: untyped attack bonus vs marked target */
  if (victim && !IS_NPC(ch) && is_inquisitor_studied_target(ch, victim))
  {
    int studied_bonus = get_inquisitor_studied_target_bonus(ch);
    if (studied_bonus > 0)
    {
      bonuses[BONUS_TYPE_CIRCUMSTANCE] += studied_bonus;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", studied_bonus, "Studied Target");
    }
  }

  /* Inquisitor Enhanced Bane - attack bonus against judgment target */
  if (victim && !IS_NPC(ch) && HAS_REAL_FEAT(ch, FEAT_JUDGEMENT))
  {
    int bane_attack = 0;
    bool applies = false;

    /* Check if target matches judgment target directly */
    if (GET_JUDGEMENT_TARGET(ch) && victim == GET_JUDGEMENT_TARGET(ch))
    {
      applies = true;
    }
    /* Check rank 4 - AoE effect on all creatures of same type as judgment target */
    else if (GET_JUDGEMENT_TARGET(ch) && has_inquisitor_enhanced_bane_aoe(ch))
    {
      /* Compare race for NPCs, or use RACE_TYPE_HUMANOID for PCs */
      if ((!IS_NPC(victim) && !IS_NPC(GET_JUDGEMENT_TARGET(ch))) ||
          (IS_NPC(victim) && IS_NPC(GET_JUDGEMENT_TARGET(ch)) &&
           GET_RACE(victim) == GET_RACE(GET_JUDGEMENT_TARGET(ch))))
      {
        applies = true;
      }
    }

    if (applies)
    {
      bane_attack = get_inquisitor_enhanced_bane_attack(ch);
      if (bane_attack > 0)
      {
        bonuses[BONUS_TYPE_UNDEFINED] += bane_attack;
        if (display)
          send_to_char(ch, "%2d: %-50s\r\n", bane_attack, "Enhanced Bane");
      }
    }
  }

  /* Inquisitor Favored Enemy Enhancement - attack bonus against chosen creature types */
  if (victim && !IS_NPC(ch))
  {
    int favored_enemy_tohit = get_inquisitor_favored_enemy_attack_bonus(ch, victim);
    if (favored_enemy_tohit > 0)
    {
      bonuses[BONUS_TYPE_UNDEFINED] += favored_enemy_tohit;
      if (display)
        send_to_char(ch, "%2d: %-50s\r\n", favored_enemy_tohit, "Favored Enemy Enhancement");
    }
  }

  if (!IS_NPC(ch) && has_loremaster_secret(ch, LOREMASTER_SECRET_WEAPON_TRICK))
  {
    bonuses[BONUS_TYPE_UNDEFINED] += 1;
    if (display)
      send_to_char(ch, " 1: %-50s\r\n", "Loremaster Weapon Trick");
  }

  {
    int accuracy = legendary_foundation_weapon(ch, wielded, false);
    bonuses[BONUS_TYPE_UNDEFINED] += accuracy;
    if (display && accuracy)
      send_to_char(ch, "%2d: %-50s\r\n", accuracy, "Legendary Accuracy (subject to attack cap)");
  }

  if (attack_type == ATTACK_TYPE_RANGED && ammo)
  {
    int range_penalty = ranged_range_penalty(ch, victim, wielded);
    bonuses[BONUS_TYPE_UNDEFINED] += range_penalty;
    if (display && range_penalty)
      send_to_char(ch, "%2d: %-50s\r\n", range_penalty, "Weapon range increments");
  }

  if (attack_type == ATTACK_TYPE_PRIMARY)
    calc_bab += class_opening_accuracy(ch, victim, bonuses[BONUS_TYPE_INSIGHT]);

  if (!ch->char_specials.ranged_touch_roll && attack_type != ATTACK_TYPE_ELDRITCH_BLAST &&
      attack_type != ATTACK_TYPE_PSIONICS)
    bonuses[BONUS_TYPE_MORALE] = MAX(bonuses[BONUS_TYPE_MORALE], religion_blessing_value(ch, CHURCH_ATTACK));

  if (!ch->char_specials.ranged_touch_roll && attack_type != ATTACK_TYPE_ELDRITCH_BLAST &&
      attack_type != ATTACK_TYPE_PSIONICS && !is_evolution_attack(attack_type))
  {
    int destiny_insight=epic_destiny_death_knight_insight(ch,false);
    if(destiny_insight)
      calc_bab+=MIN(epic_typed_increment(ch,APPLY_HITROLL,0,BONUS_TYPE_INSIGHT,destiny_insight),
                    MAX(0,destiny_insight-MAX(0,bonuses[BONUS_TYPE_INSIGHT])));
  }

  {
    int morale = oracle_battle_morale(ch);
    int improvement = epic_typed_increment(ch, APPLY_HITROLL, 0, BONUS_TYPE_MORALE, morale);
    bonuses[BONUS_TYPE_MORALE] = MAX(bonuses[BONUS_TYPE_MORALE], improvement);
  }
  /* Add up all the bonuses */
  for (i = 0; i < NUM_BONUS_TYPES; i++)
    calc_bab += bonuses[i];

  int maximum_bab = get_attack_bonus_cap(ch);
  calc_bab += maximum_bab - MAX_BAB;
  if (affected_by_spell(ch, AFFECT_EPIC_MUMMY_DREAD))
  {
    calc_bab = MIN(maximum_bab, calc_bab) - 4;
    if (display)
      send_to_char(ch, "-4: %-50s\r\n", "Mummy dread");
  }

  if (attack_type == ATTACK_TYPE_RANGED || attack_type == ATTACK_TYPE_PSIONICS ||
      attack_type == ATTACK_TYPE_ELDRITCH_BLAST)
    formation_penalty = formation_ranged_penalty(ch, victim);
  if (display && formation_penalty)
    send_to_char(ch, "%2d: %-50s\r\n", formation_penalty, "Ranged formation penalties");

  if (display)
  {
    send_to_char(ch, "\tC");
    draw_line(ch, 80, '-', '-');
    send_to_char(ch, "\tn");
    send_to_char(ch, "%2d: %-50s\r\n", MIN(maximum_bab, calc_bab) + formation_penalty, "Total Mod");
    if (calc_bab >= maximum_bab)
    {
      send_to_char(ch, "%2d: %-50s\r\n", maximum_bab, "Capped At");
    }
  }

  if (ORACLE_HAS_CURSE(ch, ORACLE_POWERLESS_PROPHECY) && FIGHTING(ch) &&
      time(NULL) < ch->player_specials->oracle_prophecy_until)
    formation_penalty -= 2;
  return MIN(maximum_bab, calc_bab) + formation_penalty;
}

/* compute a combat maneuver bonus (attack) value */
int compute_cmb(struct char_data *ch,     /* Attacker */
                int combat_maneuver_type) /* Type of combat maneuver */
{
  int cm_bonus = 0; /* combat maneuver bonus */

  /* CMB = Base attack bonus + Strength modifier + special size modifier */
  cm_bonus += BAB(ch);
  /* Creatures that are size Tiny or smaller use their Dexterity modifier in place of their Strength modifier to determine their CMB. */
  if (GET_SIZE(ch) > SIZE_TINY)
    cm_bonus += GET_STR_BONUS(ch);
  else
    cm_bonus += GET_DEX_BONUS(ch);
  cm_bonus += size_modifiers[GET_SIZE(ch)];
  /* misc here*/

  if (has_teamwork_feat(ch, FEAT_COORDINATED_MANEUVERS))
    cm_bonus += 2;

  // vampire bonuses / penalties for feeding
  cm_bonus += vampire_last_feeding_adjustment(ch);

  cm_bonus -= get_char_affect_modifier(ch, AFFECT_LEVEL_DRAIN, APPLY_SPECIAL);

  switch (combat_maneuver_type)
  {
  case COMBAT_MANEUVER_TYPE_KNOCKDOWN:
    break;
  case COMBAT_MANEUVER_TYPE_KICK:
    break;
  case COMBAT_MANEUVER_TYPE_DISARM:
    cm_bonus += final_batch_blade_bonus(ch);
    if (HAS_FEAT(ch, FEAT_IMPROVED_DISARM))
      cm_bonus += 2;
    break;
  case COMBAT_MANEUVER_TYPE_GRAPPLE:
    if (HAS_FEAT(ch, FEAT_IMPROVED_GRAPPLE))
      cm_bonus += 2;
    if (has_teamwork_feat(ch, FEAT_COORDINATED_MANEUVERS))
      cm_bonus += 2; // doubled for grapple
    break;
  case COMBAT_MANEUVER_TYPE_PIN:
    if (HAS_FEAT(ch, FEAT_IMPROVED_GRAPPLE))
      cm_bonus += 2;
    break;
  case COMBAT_MANEUVER_TYPE_INIT_GRAPPLE:
    if (HAS_FEAT(ch, FEAT_IMPROVED_GRAPPLE))
      cm_bonus += 2;
    break;
  case COMBAT_MANEUVER_TYPE_REVERSAL:
    /* for grapple reversals, the person attempting the reversal can use their
                 escape artist instead of their cmb */
    if (compute_ability(ch, ABILITY_ESCAPE_ARTIST) > cm_bonus)
      cm_bonus = compute_ability(ch, ABILITY_ESCAPE_ARTIST);
    cm_bonus += ORACLE_WAVES_FLUID_BONUS(ch);

    if (HAS_FEAT(ch, FEAT_IMPROVED_GRAPPLE))
      cm_bonus += 2;
    break;
  case COMBAT_MANEUVER_TYPE_UNDEFINED:
  default:
    break;
  }

  /*cmb penalty if you aren't attempting grapple related checks while being grappled */
  if (combat_maneuver_type != COMBAT_MANEUVER_TYPE_REVERSAL &&
      combat_maneuver_type != COMBAT_MANEUVER_TYPE_INIT_GRAPPLE &&
      combat_maneuver_type != COMBAT_MANEUVER_TYPE_GRAPPLE &&
      combat_maneuver_type != COMBAT_MANEUVER_TYPE_PIN &&
      (AFF_FLAGGED(ch, AFF_GRAPPLED) || AFF_FLAGGED(ch, AFF_ENTANGLED)))
    cm_bonus -= 2;

  if (combat_maneuver_type == COMBAT_MANEUVER_TYPE_REVERSAL &&
      ORACLE_HAS_FLAME_REVELATION(ch, ORACLE_FLAME_CINDER_DANCE)) cm_bonus += 2;
  // send_to_char(ch, "<CMB:%d> ", cm_bonus);

  return cm_bonus;
}

/* compute a combat maneuver defense value */
int compute_cmd(struct char_data *vict,   /* Defender */
                int combat_maneuver_type) /* Type of combat maneuver */
{
  int cm_defense =
      9; /* combat maneuver defense, should be 10 but if the difference is 0, then you failed your defense */

  legendary_foundations_refresh(vict);
  cm_defense += legendary_foundation_maneuver(vict, combat_maneuver_type);

  switch (combat_maneuver_type)
  {
  case COMBAT_MANEUVER_TYPE_KNOCKDOWN:
    break;
  case COMBAT_MANEUVER_TYPE_KICK:
    break;
  case COMBAT_MANEUVER_TYPE_DISARM:
    cm_defense += final_batch_blade_bonus(vict);
    if (HAS_FEAT(vict, FEAT_IMPROVED_DISARM))
      cm_defense += 2;
    break;
  case COMBAT_MANEUVER_TYPE_GRAPPLE:
    if (HAS_FEAT(vict, FEAT_IMPROVED_GRAPPLE))
      cm_defense += 2;
    break;
  case COMBAT_MANEUVER_TYPE_PIN:
    if (HAS_FEAT(vict, FEAT_IMPROVED_GRAPPLE))
      cm_defense += 2;
    break;
  case COMBAT_MANEUVER_TYPE_INIT_GRAPPLE:
    if (HAS_FEAT(vict, FEAT_IMPROVED_GRAPPLE))
      cm_defense += 2;
    break;
  case COMBAT_MANEUVER_TYPE_REVERSAL:
    if (HAS_FEAT(vict, FEAT_IMPROVED_GRAPPLE))
      cm_defense += 2;
    break;
  case COMBAT_MANEUVER_TYPE_UNDEFINED:
  default:
    break;
  }

  if (has_teamwork_feat(vict, FEAT_COORDINATED_DEFENSE))
    cm_defense += 2;

  // vampire bonuses / penalties for feeding
  cm_defense += vampire_last_feeding_adjustment(vict);

  cm_defense -= get_char_affect_modifier(vict, AFFECT_LEVEL_DRAIN, APPLY_SPECIAL);

  /* CMD = 10 + Base attack bonus + Strength modifier + Dexterity modifier + special size modifier + miscellaneous modifiers */
  cm_defense += BAB(vict);
  cm_defense += epic_destiny_maneuver(vict,combat_maneuver_type);
  cm_defense += GET_STR_BONUS(vict);
  /* A flat-footed creature does not add its Dexterity bonus to its CMD.*/
  if (!AFF_FLAGGED(vict, AFF_FLAT_FOOTED))
    cm_defense += GET_DEX_BONUS(vict);
  cm_defense += size_modifiers[GET_SIZE(vict)];

  /*cmd penalty if you aren't defending from grapple related checks while being grappled*/
  if (combat_maneuver_type != COMBAT_MANEUVER_TYPE_REVERSAL &&
      combat_maneuver_type != COMBAT_MANEUVER_TYPE_INIT_GRAPPLE &&
      combat_maneuver_type != COMBAT_MANEUVER_TYPE_GRAPPLE &&
      (AFF_FLAGGED(vict, AFF_GRAPPLED) || AFF_FLAGGED(vict, AFF_ENTANGLED)))
    cm_defense -= 2;

  /* misc here */

  /* for grapple reversals, the person attempting the reversal can use their
               escape artist instead of their cmb */
  if (combat_maneuver_type == COMBAT_MANEUVER_TYPE_REVERSAL &&
      compute_ability(vict, ABILITY_ESCAPE_ARTIST) > cm_defense)
    cm_defense = compute_ability(vict, ABILITY_ESCAPE_ARTIST);

  /* immobile defense! */
  if (HAS_FEAT(vict, FEAT_IMMOBILE_DEFENSE) && affected_by_spell(vict, SKILL_DEFENSIVE_STANCE))
    cm_defense += CLASS_LEVEL(vict, CLASS_STALWART_DEFENDER) / 2;

  /* should include: A creature can also add any circumstance,
   * deflection, dodge, insight, luck, morale, profane, and sacred bonuses to
   * AC to its CMD. Any penalties to a creature's AC also apply to its CMD. */

  if ((combat_maneuver_type == COMBAT_MANEUVER_TYPE_GRAPPLE ||
       combat_maneuver_type == COMBAT_MANEUVER_TYPE_INIT_GRAPPLE ||
       combat_maneuver_type == COMBAT_MANEUVER_TYPE_PIN ||
       combat_maneuver_type == COMBAT_MANEUVER_TYPE_KNOCKDOWN ||
       combat_maneuver_type == COMBAT_MANEUVER_TYPE_FORCED_MOVEMENT) &&
      ORACLE_HAS_FLAME_REVELATION(vict, ORACLE_FLAME_CINDER_DANCE)) cm_defense += 2;
  if (combat_maneuver_type == COMBAT_MANEUVER_TYPE_GRAPPLE ||
      combat_maneuver_type == COMBAT_MANEUVER_TYPE_INIT_GRAPPLE ||
      combat_maneuver_type == COMBAT_MANEUVER_TYPE_PIN)
    cm_defense += ORACLE_WAVES_FLUID_BONUS(vict);
  if (combat_maneuver_type == COMBAT_MANEUVER_TYPE_KNOCKDOWN ||
      combat_maneuver_type == COMBAT_MANEUVER_TYPE_FORCED_MOVEMENT)
    cm_defense += ORACLE_STONE_STABILITY_BONUS(vict);
  // send_to_char(vict, "<CMD:%d>", cm_defense);

  return cm_defense;
}

/* basic check for combat maneuver success, + incoming bonus (or negative value for penalty
 * this returns the level of success or failure, which applies in cases such as bull rush
 * 1 or higher = success, 0 or lower = failure */
int combat_maneuver_check(struct char_data *ch, struct char_data *vict, int combat_maneuver_type,
                          int attacker_bonus)
{
  int attack_roll = d20(ch);
  int cm_bonus = attacker_bonus; /* combat maneuver bonus */
  int cm_defense = 0;            /* combat maneuver defense */
  int result = 0;

  if (!ch)
  {
    log("ERR: combat_maneuver_check has no ch! (act.offensive.c)");
    return 0;
  }
  if (!vict)
  {
    log("ERR: combat_maneuver_check has no vict! (act.offensive.c)");
    return 0;
  }

  if (combat_maneuver_type == COMBAT_MANEUVER_TYPE_FORCED_MOVEMENT && legendary_grounded(vict))
    return 0;

  /* CMB = Base attack bonus + Strength modifier + special size modifier, etc */
  cm_bonus += compute_cmb(ch, combat_maneuver_type) + attack_roll;
  if (HAS_FEAT(ch, FEAT_WEAPON_MASTERY_2) &&
      (GET_EQ(ch, WEAR_WIELD_1) || GET_EQ(ch, WEAR_WIELD_OFFHAND || GET_EQ(ch, WEAR_WIELD_2H))))
    cm_bonus += 6;

  /* CMD = 10 + Base attack bonus + Strength modifier + Dexterity modifier + special size modifier + miscellaneous modifiers */
  cm_defense = compute_cmd(vict, combat_maneuver_type);
  cm_defense += epic_chassis_bonus(vict, combat_maneuver_type);
  cm_bonus += legendary_technique_maneuver(ch, combat_maneuver_type, false);
  cm_defense += legendary_technique_maneuver(vict, combat_maneuver_type, true);
  if (HAS_FEAT(vict, FEAT_WEAPON_MASTERY_2) &&
      (GET_EQ(vict, WEAR_WIELD_1) ||
       GET_EQ(vict, WEAR_WIELD_OFFHAND || GET_EQ(vict, WEAR_WIELD_2H))))
    cm_defense += 6;

  /* other modifications based on what type of maneuver (note: the combat maneuver
             type also gets carried to compute_cmb()/compute_cmd() */
  switch (combat_maneuver_type)
  {
  case COMBAT_MANEUVER_TYPE_REVERSAL:
    cm_defense += 5; /* current grappler gets bonus to maintain grapple */
    break;
  default:
    break;
  }

  /* result! */
  result = cm_bonus - cm_defense;

  /* handle results! */
  /* easy outs:  natural 20 roll is success, natural 1 is failure */
  if (attack_roll == 20)
  {
    if (result > 1)
      return result; /* big success? */
    else
      return 1;
  }
  else if (attack_roll == 1)
  {
    if (result < 0)
      return result; /* big failure? */
    else
      return 0;
  }

  else /* roll 2-19 */
    return result;
}

/*
 * Perform an attack, returns the difference of the attacker's roll and the defender's
 * AC.  This value can be negative, and will be on a miss.  Does not deal damage, only
 * checks to see if the attack was successful!
 *
 * Valid attack_type(s) are:
 *   ATTACK_TYPE_PRIMARY : Primary hand attack.
 *   ATTACK_TYPE_OFFHAND : Offhand attack.
 *   ATTACK_TYPE_RANGED  : Ranged attack.
 *   ATTACK_TYPE_UNARMED : Unarmed attack.
 *   ATTACK_TYPE_PRIMARY_SNEAK : impromptu sneak attack, primary hand
 *   ATTACK_TYPE_OFFHAND_SNEAK : impromptu sneak attack, offhand   */
static int perform_attack_roll(struct char_data *ch,     /* Attacker */
                               struct char_data *victim, /* Defender */
                               int attack_type,          /* Type of attack */
                               int is_touch,             /* TRUE/FALSE this is a touch attack? */
                               int attack_number, int extra_bonus, bool show_roll)
{
  if (!ch || !victim || IN_ROOM(ch) == NOWHERE || IN_ROOM(ch) != IN_ROOM(victim))
    return -1;

  if (!combat_attack_in_range(ch, victim, attack_type,
                              is_touch ? NULL : get_wielded(ch, attack_type)))
    return -1;

  if (is_touch &&
      (attack_type == ATTACK_TYPE_RANGED || attack_type == ATTACK_TYPE_PSIONICS ||
       attack_type == ATTACK_TYPE_ELDRITCH_BLAST) &&
      rand_number(1, 100) <= ranged_concealment(ch, victim, attack_type))
    return -1;

  //  struct obj_data *wielded = get_wielded(ch, attack_type);

  // protection from evil prevents evil summons from being able to attack you
  if (IS_NPC(ch) && IS_EVIL(ch) && victim && AFF_FLAGGED(victim, AFF_PROTECT_EVIL) &&
      isSummonMob(GET_MOB_VNUM(ch)))
  {
    // if the summoned mob has spell resistance, they can potentially bypass the protection from evil
    if (!mag_resistance(victim, ch, 0))
    {
      send_to_char(ch, "\tW[\tDPROTECT-EVIL\tW]\tn ");
      act("You are unable to attack $N!", FALSE, ch, 0, victim, TO_CHAR);
      send_to_char(victim, "\tW[\tDPROTECT-EVIL\tW]\tn ");
      act("$n is unable to attack You!", FALSE, ch, 0, victim, TO_VICT);
      act("$n is unable to attack $N!", FALSE, ch, 0, victim, TO_NOTVICT);
      return -1;
    }
  }
  if (IS_NPC(ch) && IS_GOOD(ch) && victim && AFF_FLAGGED(victim, AFF_PROTECT_GOOD) &&
      isSummonMob(GET_MOB_VNUM(ch)))
  {
    // if the summoned mob has spell resistance, they can potentially bypass the protection from good
    if (!mag_resistance(victim, ch, 0))
    {
      send_to_char(ch, "\tW[\tDPROTECT-GOOD\tW]\tn ");
      act("You are unable to attack $N!", FALSE, ch, 0, victim, TO_CHAR);
      send_to_char(victim, "\tW[\tDPROTECT-GOOD\tW]\tn ");
      act("$n is unable to attack You!", FALSE, ch, 0, victim, TO_VICT);
      act("$n is unable to attack $N!", FALSE, ch, 0, victim, TO_NOTVICT);
      return -1;
    }
  }

  bool previous_touch_roll = ch->char_specials.ranged_touch_roll;
  int attack_bonus;
  ch->char_specials.ranged_touch_roll =
      is_touch && (attack_type == ATTACK_TYPE_RANGED || attack_type == ATTACK_TYPE_PSIONICS ||
                   attack_type == ATTACK_TYPE_ELDRITCH_BLAST);
  attack_bonus = compute_attack_bonus(ch, victim, attack_type);
  ch->char_specials.ranged_touch_roll = previous_touch_roll;
  int victim_ac = compute_armor_class(ch, victim, is_touch, MODE_ARMOR_CLASS_NORMAL);

  if (victim && IS_NPC(ch) && MOB_FLAGGED(ch, MOB_GOLEM) && ch->master && !IS_NPC(ch->master) &&
      FIGHTING(ch->master) == victim)
  {
    attack_bonus += get_artificer_targeting_lattice_i_rank(ch->master);
  }

  if (victim && IS_NPC(ch) && MOB_FLAGGED(ch, MOB_GOLEM) && ch->master && !IS_NPC(ch->master) &&
      ch->master->char_specials.saved.golem_directive == GOLEM_DIRECTIVE_PRESSURE)
  {
    attack_bonus += get_artificer_tactical_directives_rank(ch->master);
  }

  /* Perfect Deflection: negate one incoming ranged/bomb attack and reflect force damage */
  if (victim && AFF_FLAGGED(victim, AFF_PERFECT_DEFLECTION_ACTIVE) &&
      attack_type == ATTACK_TYPE_RANGED)
  {
    /* consume the stance */
    REMOVE_BIT_AR(AFF_FLAGS(victim), AFF_PERFECT_DEFLECTION_ACTIVE);

    send_to_char(victim, "\tCYou perfectly deflect the incoming attack!\tn\r\n");
    act("$n angles the attack aside and redirects it!", FALSE, victim, 0, ch, TO_ROOM);
    act("Your attack is turned back on you!", FALSE, victim, 0, ch, TO_VICT);

    /* reflect force damage back to the attacker */
    damage(victim, ch, dice(MAX(1, GET_LEVEL(victim) / 2), 6) + MAX(0, GET_INT_BONUS(victim)),
           PSIONIC_ENERGY_RAY, DAM_FORCE, FALSE);

    return -1; /* treated as a miss/negated */
  }

  /* Deflective Screen: +2 AC vs ranged while shield/armor active */
  if (attack_type == ATTACK_TYPE_RANGED)
  {
    if (has_deflective_screen(victim) && (affected_by_spell(victim, PSIONIC_FORCE_SCREEN) ||
                                          affected_by_spell(victim, PSIONIC_INERTIAL_ARMOR)))
    {
      victim_ac += get_deflective_screen_ranged_ac_bonus(victim);
    }
  }

  if (GET_TOUCH_SPELL_QUEUED(ch) == SPELL_SHOCKING_GRASP && is_touch && is_wearing_metal(victim))
    attack_bonus += 3;

  attack_bonus += extra_bonus;
  int diceroll = bloodline_conviction_roll(ch, d20(ch), BLOODLINE_ROLL_ATTACK);
  int result = ((attack_bonus + diceroll) - victim_ac);

  if (show_roll)
    send_to_char(ch, "Bomb attack roll: 1d20 = %d, %+d bonus = %d vs touch AC %d (%s).\r\n",
                 diceroll, attack_bonus, diceroll + attack_bonus, victim_ac,
                 result >= 0 ? "hit" : "miss");

  //  if (attack_type == ATTACK_TYPE_RANGED) {
  /* 1d20 + base attack bonus + Dexterity modifier + size modifier + range penalty */
  /* Range penalty - only if victim is in a different room. */
  //  } else if (attack_type == ATTACK_TYPE_PRIMARY) {
  /* 1d20 + base attack bonus + Strength modifier + size modifier */
  //  } else if (attack_type == ATTACK_TYPE_OFFHAND) {
  /* 1d20 + base attack bonus + Strength modifier + size modifier */
  //  }

  if (DEBUGMODE)
  {
    send_to_char(ch, "DEBUG: attack bonus: %d, diceroll: %d, victim_ac: %d, result: %d\r\n",
                 attack_bonus, diceroll, victim_ac, result);
  }

  return result;
}

int attack_roll(struct char_data *ch, struct char_data *victim, int attack_type, int is_touch,
                int attack_number)
{
  return perform_attack_roll(ch, victim, attack_type, is_touch, attack_number, 0, FALSE);
}

int bomb_attack_roll(struct char_data *ch, struct char_data *victim)
{
  return perform_attack_roll(ch, victim, ATTACK_TYPE_RANGED, TRUE, 1, 0, TRUE);
}

/*
 * Perform an attack, returns the difference of the attacker's roll and the defender's
 * AC.  This value can be negative, and will be on a miss.  Does not deal damage, only
 * checks to see if the attack was successful!
 *
 * This version includes a chance to critical and will return 999 if
 * it's a critical hit.
 *
 * Valid attack_type(s) are:
 *   ATTACK_TYPE_PRIMARY : Primary hand attack.
 *   ATTACK_TYPE_OFFHAND : Offhand attack.
 *   ATTACK_TYPE_RANGED  : Ranged attack.
 *   ATTACK_TYPE_UNARMED : Unarmed attack.
 *   ATTACK_TYPE_PRIMARY_SNEAK : impromptu sneak attack, primary hand
 *   ATTACK_TYPE_OFFHAND_SNEAK : impromptu sneak attack, offhand   */
int attack_roll_with_critical(struct char_data *ch,     /* Attacker */
                              struct char_data *victim, /* Defender */
                              int attack_type,          /* Type of attack */
                              int is_touch,             /* TRUE/FALSE this is a touch attack? */
                              int attack_number,        /* Attack number, determines penalty. */
                              int critical_threshold)   /* Minimum roll # required to crit */
{
  if (!ch || !victim || IN_ROOM(ch) == NOWHERE || IN_ROOM(ch) != IN_ROOM(victim))
    return -1;

  if (!combat_attack_in_range(ch, victim, attack_type,
                              is_touch ? NULL : get_wielded(ch, attack_type)))
    return -1;

  if (is_touch &&
      (attack_type == ATTACK_TYPE_RANGED || attack_type == ATTACK_TYPE_PSIONICS ||
       attack_type == ATTACK_TYPE_ELDRITCH_BLAST) &&
      rand_number(1, 100) <= ranged_concealment(ch, victim, attack_type))
    return -1;

  //  struct obj_data *wielded = get_wielded(ch, attack_type);

  bool previous_touch_roll = ch->char_specials.ranged_touch_roll;
  int attack_bonus;
  ch->char_specials.ranged_touch_roll =
      is_touch && (attack_type == ATTACK_TYPE_RANGED || attack_type == ATTACK_TYPE_PSIONICS ||
                   attack_type == ATTACK_TYPE_ELDRITCH_BLAST);
  attack_bonus = compute_attack_bonus(ch, victim, attack_type);
  ch->char_specials.ranged_touch_roll = previous_touch_roll;
  int victim_ac = compute_armor_class(ch, victim, is_touch, MODE_ARMOR_CLASS_NORMAL);

  if (victim && IS_NPC(ch) && MOB_FLAGGED(ch, MOB_GOLEM) && ch->master && !IS_NPC(ch->master) &&
      FIGHTING(ch->master) == victim)
  {
    attack_bonus += get_artificer_targeting_lattice_i_rank(ch->master);
  }

  if (victim && IS_NPC(ch) && MOB_FLAGGED(ch, MOB_GOLEM) && ch->master && !IS_NPC(ch->master) &&
      ch->master->char_specials.saved.golem_directive == GOLEM_DIRECTIVE_PRESSURE)
  {
    attack_bonus += get_artificer_tactical_directives_rank(ch->master);
  }

  int diceroll = bloodline_conviction_roll(ch, d20(ch), BLOODLINE_ROLL_ATTACK);
  if (diceroll >= critical_threshold &&
      is_critical_hit(ch, NULL, diceroll, attack_bonus, victim_ac, victim, critical_threshold) &&
      !IS_IMMUNE_CRITS(ch, victim))
    return final_batch_cancel_critical(ch) ? 0 : 999;
  int result = ((attack_bonus + diceroll) - victim_ac);

  //  if (attack_type == ATTACK_TYPE_RANGED) {
  /* 1d20 + base attack bonus + Dexterity modifier + size modifier + range penalty */
  /* Range penalty - only if victim is in a different room. */
  //  } else if (attack_type == ATTACK_TYPE_PRIMARY) {
  /* 1d20 + base attack bonus + Strength modifier + size modifier */
  //  } else if (attack_type == ATTACK_TYPE_OFFHAND) {
  /* 1d20 + base attack bonus + Strength modifier + size modifier */
  //  }

  if (DEBUGMODE)
  {
    send_to_char(ch, "DEBUG: attack bonus: %d, diceroll: %d, victim_ac: %d, result: %d\r\n",
                 attack_bonus, diceroll, victim_ac, result);
  }

  return result;
}

/* Perform an attack of opportunity (ch attacks victim).
 * Very simple, single hit with applied penalty (or bonus!) from ch to victim.
 *
 * If return value is != 0, then attack was a success.  If < 0, victim died.  If > 0 then it is the
 * amount of damage dealt.
 */
int attack_of_opportunity(struct char_data *ch, struct char_data *victim, int penalty)
{
  int max_aoo = 1; /* Base 1 AoO per round */

  if (!ch || !victim || AFF_FLAGGED(ch,AFF_PETRIFIED)) return 0;

  /* Ghost perk: immune to attacks of opportunity */
  if (!IS_NPC(victim) && has_ghost(victim))
    return 0;

  if (AFF_FLAGGED(ch, AFF_FLAT_FOOTED) && !HAS_FEAT(ch, FEAT_COMBAT_REFLEXES))
    return 0;

  if (AFF_FLAGGED(ch, AFF_GRAPPLED) || AFF_FLAGGED(ch, AFF_ENTANGLED))
    return 0;

  /* Calculate max AoO per round */
  if (HAS_FEAT(ch, FEAT_COMBAT_REFLEXES))
    max_aoo = GET_DEX_BONUS(ch);

  /* Tactical Fighter perks: Combat Reflexes I and II (Warrior) */
  max_aoo += get_perk_rank(ch, PERK_FIGHTER_COMBAT_REFLEXES_1, CLASS_WARRIOR);
  max_aoo += get_perk_rank(ch, PERK_FIGHTER_COMBAT_REFLEXES_2, CLASS_WARRIOR);

  /* Opportunist perk (Rogue) */
  if (!IS_NPC(ch))
    max_aoo += get_perk_aoo_bonus(ch);

  if (GET_TOTAL_AOO(ch) < max_aoo)
  {
    GET_TOTAL_AOO(ch)
    ++;
    return hit(ch, victim, TYPE_ATTACK_OF_OPPORTUNITY, DAM_RESERVED_DBC, penalty, FALSE);
  }
  else
  {
    return 0; /* No attack, out of AOOs for this round. */
  }
}

/* Perform an attack of opportunity from every character engaged with ch. */
void attacks_of_opportunity(struct char_data *victim, int penalty)
{
  struct char_data *ch;

  /* Check each char in the room, if it is engaged with victim, give it an AOO */
  for (ch = world[victim->in_room].people; ch; ch = ch->next_in_room)
  {
    /* Check engaged. */
    if (FIGHTING(ch) == victim)
    {
      attack_of_opportunity(ch, victim, penalty);
    }
  }
}

/* Perform an attack of opportunity from every character engaged with ch. */
void teamwork_attacks_of_opportunity(struct char_data *victim, int penalty, int featnum)
{
  struct char_data *ch;

  /* Check each char in the room, if it is engaged with victim, give it an AOO */
  for (ch = world[victim->in_room].people; ch; ch = ch->next_in_room)
  {
    /* Check engaged. */
    if (FIGHTING(ch) == victim && has_teamwork_feat(ch, featnum))
    {
      attack_of_opportunity(ch, victim, penalty);
    }
  }
}

int wildshape_weapon_type(struct char_data *ch)
{
  int w_type_array[NUM_ATTACK_TYPES];
  int weapon_type = TYPE_HIT;
  int count = 0;
  int race = 0;

  /* clear some quick outs */
  if (!ch)
    return TYPE_HIT;
  if (!IS_WILDSHAPED(ch) && !IS_MORPHED(ch))
    return TYPE_HIT;

  if (!IS_MORPHED(ch))
  { /* disguise or wildshape */
    int i;
    race = GET_DISGUISE_RACE(ch);

    /* loop through the race attack type list to add valid types to our array */
    for (i = 0; i < NUM_ATTACK_TYPES; i++)
    {
      if (race_list[race].attack_types[i])
      {
        w_type_array[count++] = i + TYPE_HIT;
      }
    }

    if (DEBUGMODE)
    {
      send_to_char(ch, "Count: %d | ", count);
      for (i = 0; i < count; i++)
      {
        send_to_char(ch, "%d ", w_type_array[i]);
      }
      send_to_char(ch, "\r\n");
    }

    /* list built, pick random */
    if (count <= 0) /* dummy check */
      weapon_type = TYPE_HIT;
    else
      weapon_type = w_type_array[rand_number(0, count - 1)];
  } /* handle old shapechange system */
  else
  {
    count = 0;
    race = IS_MORPHED(ch);
    switch (race)
    {
    case RACE_TYPE_HUMANOID:
    case RACE_TYPE_UNDEAD:
    case RACE_TYPE_GIANT:
    case RACE_TYPE_CONSTRUCT:
    case RACE_TYPE_ELEMENTAL:
    case RACE_TYPE_FEY:
    case RACE_TYPE_MONSTROUS_HUMANOID:
    case RACE_TYPE_OUTSIDER:
    case RACE_TYPE_PLANT:
      w_type_array[count] = TYPE_HIT;
      w_type_array[++count] = TYPE_PUNCH;
      w_type_array[++count] = TYPE_SMASH;
      break;

    case RACE_TYPE_ANIMAL:
    case RACE_TYPE_DRAGON:
    case RACE_TYPE_ABERRATION:
    case RACE_TYPE_MAGICAL_BEAST:
    case RACE_TYPE_OOZE:
    case RACE_TYPE_VERMIN:
    default:
      w_type_array[count] = TYPE_BITE;
      w_type_array[++count] = TYPE_CLAW;
      w_type_array[++count] = TYPE_MAUL;

      break;
    }
    /* pick random */
    weapon_type = w_type_array[rand_number(0, count)];
  }
  if (IS_PIXIE(ch))
  {
    count = 0;
    w_type_array[count] = TYPE_PIERCE;
    w_type_array[++count] = TYPE_STAB;
    w_type_array[++count] = TYPE_STING;
  }

  return weapon_type;
}

/* a function that will return the weapon-type being used based on attack_type
 * and wielded data */
int determine_weapon_type(struct char_data *ch, struct char_data *victim, struct obj_data *wielded,
                          int attack_type)
{
  struct obj_data melee_profile;
  empty_launcher_melee_profile(ch, &wielded, &melee_profile, attack_type);

  int w_type = TYPE_HIT, count = 0;
  int w_type_array[NUM_ATTACK_TYPES];

  if (attack_type == ATTACK_TYPE_RANGED)
  { // ranged-attack
    if (!wielded)
      w_type = TYPE_HIT;
    else
    {
      /* check for alternative messages, damageTypes on ranged weapon */
      if (IS_SET(weapon_list[GET_OBJ_VAL(wielded, 0)].damageTypes, DAMAGE_TYPE_BLUDGEONING))
      {
        w_type_array[count] = TYPE_BLUDGEON;
        w_type_array[++count] = TYPE_CRUSH;
        w_type_array[++count] = TYPE_POUND;
      }
      if (IS_SET(weapon_list[GET_OBJ_VAL(wielded, 0)].damageTypes, DAMAGE_TYPE_PIERCING))
      {
        if (!count)
          w_type_array[count] = TYPE_PIERCE;
        else
          w_type_array[++count] = TYPE_PIERCE;
        w_type_array[++count] = TYPE_STAB;
        w_type_array[++count] = TYPE_THRUST;
      }
      if (IS_SET(weapon_list[GET_OBJ_VAL(wielded, 0)].damageTypes, DAMAGE_TYPE_SLASHING))
      {
        if (!count)
          w_type_array[count] = TYPE_SLASH;
        else
          w_type_array[++count] = TYPE_SLASH;
        w_type_array[++count] = TYPE_SLICE;
        w_type_array[++count] = TYPE_HACK;
      }

      if (count)
        w_type = w_type_array[rand_number(0, count)];
      else
        w_type = GET_OBJ_VAL(wielded, 3) + TYPE_HIT;
    }
  }
  else if (wielded && GET_OBJ_TYPE(wielded) == ITEM_WEAPON)
  { // !ranged
    count = 0;

    /* check for alternative messages, damageTypes on weapon */
    if (IS_SET(weapon_list[GET_OBJ_VAL(wielded, 0)].damageTypes, DAMAGE_TYPE_BLUDGEONING))
    {
      w_type_array[count] = TYPE_BLUDGEON;
      w_type_array[++count] = TYPE_CRUSH;
      w_type_array[++count] = TYPE_POUND;
    }
    if (IS_SET(weapon_list[GET_OBJ_VAL(wielded, 0)].damageTypes, DAMAGE_TYPE_PIERCING))
    {
      if (!count)
        w_type_array[count] = TYPE_PIERCE;
      else
        w_type_array[++count] = TYPE_PIERCE;
      w_type_array[++count] = TYPE_STAB;
      w_type_array[++count] = TYPE_THRUST;
    }
    if (IS_SET(weapon_list[GET_OBJ_VAL(wielded, 0)].damageTypes, DAMAGE_TYPE_SLASHING))
    {
      if (!count)
        w_type_array[count] = TYPE_SLASH;
      else
        w_type_array[++count] = TYPE_SLASH;
      w_type_array[++count] = TYPE_SLICE;
      w_type_array[++count] = TYPE_HACK;
    }

    if (count)
      w_type = w_type_array[rand_number(0, count)];
    else
      w_type = GET_OBJ_VAL(wielded, 3) + TYPE_HIT;
  }
  else if (IS_WILDSHAPED(ch) || IS_MORPHED(ch))
  {
    w_type = wildshape_weapon_type(ch);
  }
  else if (is_evolution_attack(attack_type))
  {
    w_type = get_evolution_attack_w_type(attack_type);
  }
  else
  { /* mobile messages or unarmed */
    if (IS_NPC(ch) && ch->mob_specials.attack_type != 0)
      w_type = ch->mob_specials.attack_type +
               TYPE_HIT; // We are a mob, and we have an attack type, so use that.

    else
      w_type = TYPE_HIT; // Generic default, barehand
  }

  return w_type;
}

/*#define DAMAGE_TYPE_BLUDGEONING        (1 << 0)
  #define DAMAGE_TYPE_SLASHING           (1 << 1)
  #define DAMAGE_TYPE_PIERCING           (1 << 2)
  #define DAMAGE_TYPE_NONLETHAL          (1 << 3) */
/*
int determine_weapon_type(struct obj_data *wielded) {
  int weapon_type_array[NUM_WEAPON_DAMAGE_TYPES];
  int i = 0, count = 0;
  int damage_type = -1;

  if (!wielded && MONK_TYPE(ch))
    return DAMAGE_TYPE_BLUDGEONING;
  else if (!wielded)
    return DAMAGE_TYPE_NONLETHAL;

  // init are array with -1 values
  for (i = 0; i < NUM_WEAPON_DAMAGE_TYPES; i++) {
    weapon_type_array[i] = -1;
  }

  // assign damage types
  if (IS_SET(weapon_list[GET_OBJ_VAL(wielded, 0)].damageTypes, DAMAGE_TYPE_BLUDGEONING)) {
    weapon_type_array[0] = DAMAGE_TYPE_BLUDGEONING;
  }
  if (IS_SET(weapon_list[GET_OBJ_VAL(wielded, 0)].damageTypes, DAMAGE_TYPE_SLASHING)) {
    weapon_type_array[1] = DAMAGE_TYPE_SLASHING;
  }
  if (IS_SET(weapon_list[GET_OBJ_VAL(wielded, 0)].damageTypes, DAMAGE_TYPE_PIERCING)) {
    weapon_type_array[2] = DAMAGE_TYPE_PIERCING;
  }
  if (IS_SET(weapon_list[GET_OBJ_VAL(wielded, 0)].damageTypes, DAMAGE_TYPE_NONLETHAL)) {
    weapon_type_array[3] = DAMAGE_TYPE_NONLETHAL;
  }

  while (damage_type == -1 && count < 99) {
    damage_type = weapon_type_array[rand_number(0, NUM_WEAPON_DAMAGE_TYPES-1)];
    count++;
  }

  if (damage_type == -1)
    return DAMAGE_TYPE_NONLETHAL;

  return damage_type;
}
 */

/* arrow imbued with spell will now activate */
void imbued_arrow(struct char_data *ch, struct char_data *vict, struct obj_data *missile)
{
  /* start with the usual dummy checks */
  if (!ch || !vict || !missile || IN_ROOM(ch) == NOWHERE || IN_ROOM(ch) != IN_ROOM(vict))
    return;

  /* imbued? */
  if (GET_OBJ_TYPE(missile) != ITEM_MISSILE || !GET_OBJ_VAL(missile, 1))
    return;

  /* messages */
  act("You watch as $p you launched at $N ignites with magical energy!", FALSE, ch, missile, vict,
      TO_CHAR);
  act("You watch as $p launched by $n ignites with magical energy!", FALSE, ch, missile, vict,
      TO_VICT);
  act("..$p ignites with magical energy as $n launches it at $N!", FALSE, ch, missile, vict,
      TO_NOTVICT);

  call_magic(ch, vict, missile, GET_OBJ_VAL(missile, 1), 0, MAGIC_LEVEL(ch), CAST_SPELL);

  /* clear the imbued spell on the arrow */
  GET_OBJ_VAL(missile, 1) = 0;

  return;
}

/* Separate negative-energy packets retain native resistance and do not create
 * extra attacks. The measured packet reports post-mitigation HP damage even
 * when it kills, so Improved Death Strike never heals from an immune target. */
static bool death_knight_hit_packets(struct char_data *ch,struct char_data *victim,int attack_type,bool *survival)
{
  int dealt=0,result,bonus;long attacker_id;bool survived=false;
  if(!epic_destiny_death_knight_insight(ch,false) ||
      is_evolution_attack(attack_type) || attack_type==ATTACK_TYPE_ELDRITCH_BLAST ||
      attack_type==ATTACK_TYPE_PSIONICS || ch->char_specials.ranged_touch_roll) return false;
  attacker_id=GET_ID(ch);bonus=ch->epic_attack_depth==1 ? ch->destiny_death_strike:0;
  result=resolve_damage_measured(ch,victim,4,TYPE_UNDEFINED,DAM_NEGATIVE,attack_type,
                                 LEG_ORIGIN_DESTINY,NULL,-1,&dealt,&survived);
  if(survived && survival) *survival=true;
  if(result<0 || survived || find_char(attacker_id)!=ch || DEAD(ch)) return result<0;
  if(bonus>0) {
    result=resolve_damage_measured(ch,victim,bonus,TYPE_UNDEFINED,DAM_NEGATIVE,attack_type,
                                   LEG_ORIGIN_DESTINY,NULL,-1,&dealt,&survived);
    if(survived && survival) *survival=true;
    if(bonus>=70 && dealt>0 && find_char(attacker_id)==ch && !DEAD(ch))
      process_destiny_healing(ch,ch,MIN(35,dealt/2),0,0);
    if(result<0) return true;
  }
  return false;
}

/* called from hit() */
void handle_missed_attack(struct char_data *ch, struct char_data *victim, int type, int w_type,
                          int dam_type, int attack_type, struct obj_data *missile)
{
  GET_CONSECUTIVE_HITS(ch) = 0;

  if (affected_by_spell(ch, SPELL_RIGHTEOUS_VIGOR))
  {
    struct affected_type *aff = NULL;
    for (aff = ch->affected; aff; aff = aff->next)
    {
      if (aff->spell == SPELL_RIGHTEOUS_VIGOR)
      {
        aff->modifier = 1;
      }
    }
  }

  /* stunning fist, quivering palm, etc need to be expended even if you miss */
  if (affected_by_spell(ch, SKILL_STUNNING_FIST))
  {
    send_to_char(ch, "You fail to land your stunning fist attack!  ");
    affect_from_char(ch, SKILL_STUNNING_FIST);
  }

  if (attack_type == ATTACK_TYPE_RANGED && missile &&
      GET_OBJ_VAL(missile, 0) == AMMO_TYPE_ARROW &&
      affected_by_spell(ch, SKILL_DEATH_ARROW))
  {
    send_to_char(ch, "You fail to land your death arrow attack!  ");
    affect_from_char(ch, SKILL_DEATH_ARROW);
  }

  if (affected_by_spell(ch, SKILL_QUIVERING_PALM))
  {
    send_to_char(ch, "You fail to land your quivering palm attack!  ");
    affect_from_char(ch, SKILL_QUIVERING_PALM);
  }

  if (affected_by_spell(ch, SKILL_SURPRISE_ACCURACY))
  {
    send_to_char(ch, "You fail to land your surprise accuracy attack!  ");
    affect_from_char(ch, SKILL_SURPRISE_ACCURACY);
  }

  if (affected_by_spell(ch, SKILL_POWERFUL_BLOW))
  {
    send_to_char(ch, "You fail to land your powerful blow!  ");
    affect_from_char(ch, SKILL_POWERFUL_BLOW);
  }

  if (affected_by_spell(ch, SKILL_CRUSHING_BLOW))
  {
    send_to_char(ch, "You fail to land your crushing blow!  ");
    affect_from_char(ch, SKILL_CRUSHING_BLOW);
  }

  if (affected_by_spell(ch, SKILL_SHATTERING_STRIKE))
  {
    send_to_char(ch, "You fail to land your shattering strike!  ");
    affect_from_char(ch, SKILL_SHATTERING_STRIKE);
  }

  if (affected_by_spell(ch, SKILL_WATER_WHIP))
  {
    send_to_char(ch, "You fail to land your water whip strike!  ");
    affect_from_char(ch, SKILL_WATER_WHIP);
  }

  if (affected_by_spell(ch, SKILL_GONG_OF_SUMMIT))
  {
    send_to_char(ch, "You fail to land your gong of the summit strike!  ");
    affect_from_char(ch, SKILL_GONG_OF_SUMMIT);
  }

  if (affected_by_spell(ch, SKILL_FIST_OF_UNBROKEN_AIR))
  {
    send_to_char(ch, "You fail to land your fist of unbroken air strike!  ");
    affect_from_char(ch, SKILL_FIST_OF_UNBROKEN_AIR);
  }

  /* Display the flavorful backstab miss messages. This should be changed so we can
   * get rid of the SKILL_ defined (and convert abilities to skills :))
   * it should be noted that it displays miss messages based on weapon-types as well */
  damage(ch, victim, 0, type == SKILL_BACKSTAB ? SKILL_BACKSTAB : w_type, dam_type, attack_type);

  /* Ranged miss */
  if (attack_type == ATTACK_TYPE_RANGED)
  {
    /* set off imbued arrow! */
    imbued_arrow(ch, victim, missile);
    /* The shot is spent. hit() destroys its transient object after resolution. */
  }

  return;
}

/* is ch sneak attacking victim? */
static int can_sneak_attack_anatomy(struct char_data *ch,struct char_data *victim,bool bypass)
{
  /* we will check for disqualifiers first */

  if (!ch || !victim) /*dumdum*/
    return FALSE;

  /* base level here!  Monk Deadly Precision supplies sneak attack dice, but
   * it still has to satisfy the normal sneak attack conditions below. */
  if (!HAS_FEAT(ch, FEAT_SNEAK_ATTACK) && get_monk_deadly_precision_dice(ch) <= 0)
    return FALSE;

  if (IS_NPC(victim) && (victim->monster_amorphous ||
      (victim->monster_incorporeal && !is_using_ghost_touch_weapon(ch)))) return FALSE;

  if (!bypass && HAS_REAL_FEAT(victim, FEAT_ESSENCE_OF_UNDEATH))
    return FALSE;

  if (HAS_SUBRACE(victim, SUBRACE_SWARM))
    return FALSE;

  /* preserve organs defended from this sneak attack */
  if (FIGHTING(ch) && KNOWS_DISCOVERY(victim, ALC_DISC_PRESERVE_ORGANS) && fortification_blocks(victim, 4) &&
      !FIGHTING(ch)->preserve_organs_procced)
    return FALSE;

  /* concealment check to avoid sneak attack */
  if (compute_concealment(victim, ch) > rand_number(1, 101))
    return FALSE;

  /* ok they don't have any easy out, and we know the attacker has sneak attack... is the target vulnerable? */

  /* Flat-footed */
  if (AFF_FLAGGED(victim, AFF_FLAT_FOOTED))
    return TRUE;

  /* No dex bonus to ac */
  if (!(has_dex_bonus_to_ac(ch, victim)))
    return TRUE;

  if (is_flanked(ch, victim))
    return TRUE;

  /* Master Assassin: sneak attack from any position */
  if (!IS_NPC(ch) && has_master_assassin(ch))
    return TRUE;

  /*  -    -   -  */

  /* not vulnerable to sneak attack! */
  return FALSE;
}

int can_sneak_attack(struct char_data *ch,struct char_data *victim)
{ return can_sneak_attack_anatomy(ch,victim,FALSE); }

/* Data structure for Fist of Unbroken Air callback */
struct fist_air_data
{
  int perk_rank;
  int monk_level;
};

/* Callback for Fist of Unbroken Air AoE */
static int fist_air_callback(struct char_data *ch, struct char_data *tch, void *data)
{
  struct fist_air_data *fist_data = (struct fist_air_data *)data;
  int force_dam = dice(2, 6) + 2; /* Base: 2d6+2 */
  int actual_force_dam;

  force_dam *= fist_data->perk_rank; /* Multiply by perk rank */

  if (!IS_NPC(tch) && PRF_FLAGGED(tch, PRF_CONDENSED))
  {
  }
  else
  {
    send_to_char(tch, "[\tCFIST-OF-UNBROKEN-AIR\tn] ");
  }

  act("\tCThe wave of force slams into $N!\tn", FALSE, ch, 0, tch, TO_NOTVICT);

  /* Apply force damage with proper resistance/absorption checking */
  actual_force_dam = damage(ch, tch, force_dam, SKILL_FIST_OF_UNBROKEN_AIR, DAM_AIR, FALSE);

  /* Only apply prone effect if damage was dealt */
  if (actual_force_dam > 0 && tch)
  {
    /* Reflex save to avoid being knocked prone */
    if (!savingthrow(ch, tch, SAVING_REFL, 0, CAST_INNATE, fist_data->monk_level / 2, NOSCHOOL))
    {
      /* Failed save - knock them down */
      if (GET_POS(tch) > POS_SITTING)
      {
        send_to_char(tch, "\tCThe force knocks you off your feet!\tn\r\n");
        act("\tC$N is knocked to the ground by the force!\tn", FALSE, ch, 0, tch, TO_NOTVICT);
        change_position(tch, POS_SITTING);
        tch->legendary_knockdown = true;
      }
    }
    else
    {
      send_to_char(tch, "You maintain your balance against the forceful blast!\r\n");
    }
  }

  return 1;
}

/* Manyshot uses the first attack roll. It never repeats critical or precision
 * damage, and each arrow resolves its own damage reduction and resistance. */
static bool resolve_manyshot_arrow(struct char_data *ch, struct char_data *victim,
                                   struct obj_data *weapon, int w_type, int dam_type)
{
  struct obj_data *arrow;
  int amount, elemental_type, elemental_die;
  long victim_id = GET_ID(victim);
  if (!current_shot || !(arrow = current_shot->extra_projectile))
    return FALSE;
  elemental_type = GET_OBJ_VAL(arrow, AMMO_VAL_DAMAGE_TYPE);
  elemental_die = GET_OBJ_VAL(arrow, AMMO_VAL_DAMAGE_DIE);
  current_shot->resolving_extra = TRUE;
  amount = compute_hit_damage(ch, victim, w_type, 10, 0, FALSE, ATTACK_TYPE_RANGED, dam_type);
  current_shot->resolving_extra = FALSE;
  amount = handle_warding(ch, victim, amount);
  if (amount < 0)
    return FALSE;
  amount = apply_damage_reduction(ch, victim, weapon, amount, FALSE, ATTACK_TYPE_RANGED);
  if (amount < 0)
    return FALSE;
  if (damage(ch, victim, amount, w_type, dam_type, ATTACK_TYPE_RANGED) < 0)
    return TRUE;
  if (elemental_type > 0 && elemental_type < NUM_DAM_TYPES && elemental_die > 0 &&
      damage(ch, victim, dice(1, MIN(100, elemental_die)), w_type, elemental_type,
             ATTACK_TYPE_RANGED) < 0)
    return TRUE;
  if (weapon)
    process_weapon_abilities(weapon, ch, victim, ACTMTD_ON_HIT, NULL);
  return find_char(victim_id) != victim || GET_POS(victim) <= POS_DEAD;
}

/* called from hit() */
int handle_successful_attack(struct char_data *ch, struct char_data *victim,
                             struct obj_data *wielded, int dam, int w_type, int type, int diceroll,
                             int is_critical, int attack_type, int dam_type,
                             struct obj_data *missile, struct legendary_attack *technique, struct epic_second_attack *epic_attack)
{
  ch->epic_attack_critical=is_critical;
  ch->epic_attack_dodged=FALSE;
  int ammo_damage_type = missile && GET_OBJ_TYPE(missile) == ITEM_MISSILE
                             ? GET_OBJ_VAL(missile, AMMO_VAL_DAMAGE_TYPE)
                             : 0;
  int ammo_damage_die = missile && GET_OBJ_TYPE(missile) == ITEM_MISSILE
                            ? GET_OBJ_VAL(missile, AMMO_VAL_DAMAGE_DIE)
                            : 0;
  struct affected_type af = {0}; /* for crippling strike */
  struct affected_type *af2;     // for hostile juxtaposition
  /* This is a bit of cruft from homeland code - It is used to activate a weapon 'special'
            under certain circumstances.  This could be refactored into something else, but it may
            actually be best to refactor the entire homeland 'specials' system and include it into
            weapon special abilities. */
  char hit_msg[32] = "";
  int sneakdam = 0; /* Additional sneak attack damage. */
  bool victim_is_dead = FALSE;
  bool native_survival = FALSE;
  bool destiny_strike = ch->epic_attack_depth==1 && ch->destiny_champion_strike>0;
  bool death_strike = ch->epic_attack_depth==1 && ch->destiny_death_strike>0;
  GET_CONSECUTIVE_HITS(ch)++;

  if (affected_by_spell(ch, SPELL_RIGHTEOUS_VIGOR))
  {
    struct affected_type *aff = NULL;
    for (aff = ch->affected; aff; aff = aff->next)
    {
      if (aff->spell == SPELL_RIGHTEOUS_VIGOR)
      {
        aff->modifier = MIN(4, aff->modifier + 1);
        GET_HIT(ch) += 2;
        break;
      }
    }
  }

  /* Wrap the message in tags for GUI mode. JTM 1/5/18 */
  // gui_combat_wrap_open(ch);

  if (is_critical)
  {
    strlcpy(hit_msg, "critical", sizeof(hit_msg));
    if (HAS_FEAT(ch, FEAT_EXPLOIT_WEAKNESS))
    {
      victim->player.exploit_weaknesses = 2;

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        act("You have exploited $N's weaknesses", TRUE, ch, 0, victim, TO_CHAR);
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        act("$n has exploited YOUR weaknesses", TRUE, ch, 0, victim, TO_VICT);
      }

      act("$n has exploited $N's weaknesses", ACT_CONDENSE_VALUE, ch, 0, victim, TO_NOTVICT);
    }
    if (HAS_REAL_FEAT(ch, FEAT_SPELL_CRITICAL) && !HAS_ELDRITCH_SPELL_CRIT(ch))
    {
      send_to_char(ch, "[\tWSPELL-CRITICAL\tn] ");
      HAS_ELDRITCH_SPELL_CRIT(ch) = true;
    }
    if (!IS_NPC(ch) && HAS_REAL_FEAT(ch, FEAT_SHADOW_MASTER) && victim &&
        !AFF_FLAGGED(victim, AFF_BLIND) && IS_SHADOW_CONDITIONS(ch) && IS_SHADOW_CONDITIONS(victim))
    {
      /* without a bonus to the challenge here, this was completely ineffective -zusuk */
      if (!savingthrow(ch, victim, SAVING_FORT, -10, CAST_INNATE,
                       (CLASS_LEVEL(ch, CLASS_SHADOW_DANCER) + ARCANE_LEVEL(ch)), ILLUSION))
      {
        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(ch, "[\tWSHADOW-BLIND SUCCESS!\tn] ");
        }

        if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(victim, "[\tRSHADOW-BLINDED!\tn] ");
        }

        new_affect(&af);
        af.spell = SPELL_BLINDNESS;
        af.duration = dice(1, 6);
        af.location = APPLY_NONE;
        af.modifier = 0;
        SET_BIT_AR(af.bitvector, AFF_BLIND);
        affect_to_char(victim, &af);
      }
      else
      {
        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(ch, "[\tWSHADOW-BLIND FAILED!\tn] ");
        }
      }
    }
  }

  /* Print descriptive tags - This needs some form of control, via a toggle
   * and also should be formatted in some standard way with standard colors.
   * This section also implement the effects of stunning fist, smite and true strike,
   * reccomended: to be moved outta here and put into their own attack
   * routines, then called as an attack action. */
  if (affected_by_spell(ch, SPELL_TRUE_STRIKE))
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
    {
    }
    else
    {
      send_to_char(ch, "[\tWTRUE-STRIKE\tn] ");
    }
    affect_from_char(ch, SPELL_TRUE_STRIKE);
  }
  if (affected_by_spell(ch, PSIONIC_INEVITABLE_STRIKE))
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
    {
    }
    else
    {
      send_to_char(ch, "[\tWINEVITABLE-STRIKE\tn] ");
    }
    affect_from_char(ch, PSIONIC_INEVITABLE_STRIKE);
  }
  /* rage powers */
  if (affected_by_spell(ch, SKILL_SURPRISE_ACCURACY))
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
    {
    }
    else
    {
      send_to_char(ch, "[\tWSURPRISE_ACCURACY\tn] ");
    }
    affect_from_char(ch, SKILL_SURPRISE_ACCURACY);
  }
  int powerful_blow_bonus = 0;
  if (affected_by_spell(ch, SKILL_POWERFUL_BLOW))
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
    {
    }
    else
    {
      send_to_char(ch, "[\tWPOWERFUL_BLOW\tn] ");
    }
    affect_from_char(ch, SKILL_POWERFUL_BLOW);
    powerful_blow_bonus += CLASS_LEVEL(ch, CLASS_BERSERKER);
    /* what is this?  because we are removing the affect, it won't
             be calculated properly in damage_bonus, so we just tag it on afterwards */
  }
  int crushing_blow_bonus = 0;
  if (affected_by_spell(ch, SKILL_CRUSHING_BLOW))
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
    {
    }
    else
    {
      send_to_char(ch, "[\tRCRUSHING_BLOW\tn] ");
    }
    affect_from_char(ch, SKILL_CRUSHING_BLOW);
    crushing_blow_bonus = dice(4, 6);
  }
  int void_strike_bonus = 0;
  if (!IS_NPC(ch) && GET_VOID_STRIKE_TIMER(ch) > 0)
  {
    if (!PRF_FLAGGED(ch, PRF_CONDENSED))
    {
      send_to_char(ch, "[\tMVOID_STRIKE\tn] ");
    }
    void_strike_bonus = dice(8, 6);
    GET_VOID_STRIKE_TIMER(ch) = 0; /* Consumed on use */
  }

  /* Clench of the North Wind - triggers on next melee attack */
  if (!IS_NPC(ch) && GET_CLENCH_NORTH_WIND_TIMER(ch) > 0)
  {
    if (!PRF_FLAGGED(ch, PRF_CONDENSED))
    {
      send_to_char(ch, "[\tCCLENCH_OF_NORTH_WIND\tn] ");
    }
    GET_CLENCH_NORTH_WIND_TIMER(ch) = 0; /* Consumed on use */
    /* Apply the ice prison effect immediately after this attack */
    perform_clenchofnorthwind(ch, victim);
  }

  int shattering_strike_bonus = 0;
  if (affected_by_spell(ch, SKILL_SHATTERING_STRIKE))
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
    {
    }
    else
    {
      send_to_char(ch, "[\tMSHATTERING_STRIKE\tn] ");
    }
    affect_from_char(ch, SKILL_SHATTERING_STRIKE);
    shattering_strike_bonus = dice(8, 8);
  }
  if (affected_by_spell(ch, SKILL_SMITE_EVIL))
  {
    if (IS_EVIL(victim))
    {
      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "[SMITE-EVIL] ");
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "[\tRSMITE-EVIL\tn] ");
      }

      act("$n performs a \tYsmiting\tn attack on $N!", ACT_CONDENSE_VALUE, ch, wielded, victim,
          TO_NOTVICT);
    }
    if (affected_by_spell(ch, SPELL_FIRE_OF_ENTANGLEMENT) && dice(1, 5) == 1)
    {
      if (!savingthrow(ch, victim, SAVING_REFL, 0, CASTING_TYPE_DIVINE, DIVINE_LEVEL(ch),
                       EVOCATION) &&
          !affected_by_spell(victim, AFFECT_ENTANGLING_FLAMES) && !mag_resistance(ch, victim, 0))
      {
        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(ch, "[ENTANGLING-FLAMES] ");
        }

        if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(victim, "[\tRENTANGLING-FLAMES\tn] ");
        }

        act("$n entangles $N in chains of flickering flame!", ACT_CONDENSE_VALUE, ch, wielded,
            victim, TO_NOTVICT);

        new_affect(&af);
        af.spell = AFFECT_ENTANGLING_FLAMES;
        af.duration = DIVINE_LEVEL(ch);
        af.location = APPLY_NONE;
        af.modifier = 0;
        SET_BIT_AR(af.bitvector, AFF_ENTANGLED);
        affect_to_char(victim, &af);
      }
    }
  }
  if (affected_by_spell(ch, SKILL_SMITE_GOOD))
  {
    if (IS_GOOD(victim))
    {
      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "[SMITE-GOOD] ");
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "[\tRSMITE-GOOD\tn] ");
      }

      act("$n performs a \tYsmiting\tn attack on $N!", ACT_CONDENSE_VALUE, ch, wielded, victim,
          TO_NOTVICT);
    }
  }
  if (affected_by_spell(ch, SKILL_SMITE_DESTRUCTION))
  {
    if (victim)
    {
      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "[DESTRUCTIVE-SMITE] ");
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "[\tRDESTRUCTIVE-SMITE\tn] ");
      }

      act("$n performs a \tYsmiting\tn attack on $N!", ACT_CONDENSE_VALUE, ch, wielded, victim,
          TO_NOTVICT);
    }
  }
  if (affected_by_spell(ch, SKILL_STUNNING_FIST))
  {
    if (!wielded || (OBJ_FLAGGED(wielded, ITEM_KI_FOCUS)) ||
        (weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily == WEAPON_FAMILY_MONK))
    {
      /* check for save */
      if (!savingthrow(ch, victim, SAVING_FORT, 0, CAST_INNATE, MONK_TYPE(ch), NOSCHOOL))
      {
        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(ch, "[STUNNING-FIST] ");
        }

        if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(victim, "[\tRSTUNNING-FIST\tn] ");
        }

        act("$n performs a \tYstunning fist\tn attack on $N!", ACT_CONDENSE_VALUE, ch, wielded,
            victim, TO_NOTVICT);

        if (!HAS_FEAT(victim, FEAT_STORM_LORD) && !char_has_mud_event(victim, eSTUNNED))
        {
          attach_mud_event(new_mud_event(eSTUNNED, victim, NULL), 6 * PASSES_PER_SEC);
        }
      }
      else
      {
        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(ch, "[\tRstunning fist saved\tn] ");
        }

        if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
        {
        }
        else
        {
          send_to_char(victim, "[\tWstunning fist saved\tn] ");
        }
      }
      /* regardless, remove affect */
      affect_from_char(ch, SKILL_STUNNING_FIST);
    }
  }
  if (affected_by_spell(ch, SKILL_QUIVERING_PALM))
  {
    if (!wielded || (OBJ_FLAGGED(wielded, ITEM_KI_FOCUS)) ||
        (weapon_list[GET_WEAPON_TYPE(wielded)].weaponFamily == WEAPON_FAMILY_MONK))
    {
      int keen_strike_bonus = HAS_FEAT(ch, FEAT_KEEN_STRIKE) * 4;
      int quivering_palm_dc = 10 + (MONK_TYPE(ch) / 2) + GET_WIS_BONUS(ch) + keen_strike_bonus;
      (void)quivering_palm_dc; /* DC computed for future use or debugging */

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "[QUIVERING-PALM] ");
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "[\tRQUIVERING-PALM\tn] ");
      }

      act("$n performs a \tYquivering palm\tn attack on $N!", ACT_CONDENSE_VALUE, ch, wielded,
          victim, TO_NOTVICT);

      /* apply quivering palm affect, muahahahah */
      if (GET_LEVEL(ch) >= GET_LEVEL(victim) &&
          !savingthrow(ch, victim, SAVING_FORT, 0, CAST_INNATE, MONK_TYPE(ch), NOSCHOOL))
      {
        if (combat_death_knight_survive_execution(ch, victim, DAM_BLUDGEON))
        {
          ch->epic_attack_dodged = TRUE;
          affect_from_char(ch, SKILL_QUIVERING_PALM);
          return dam;
        }
        /*GRAND SLAM!*/
        act("$N \tRblows up into little pieces\tn as soon as you make contact with your palm!",
            FALSE, ch, wielded, victim, TO_CHAR);
        act("You feel your body \tRblow up in to little pieces\tn as $n touches you!", FALSE, ch,
            wielded, victim, TO_VICT | TO_SLEEP);
        act("You watch as $N's body gets \tRblown into little pieces\tn from a single touch from "
            "$n!",
            FALSE, ch, wielded, victim, TO_NOTVICT);
        dam_killed_vict(ch, victim);
        /* ok, now remove quivering palm */
        affect_from_char(ch, SKILL_QUIVERING_PALM);
        return dam;
      }
      else
      { /* failed, but quivering palm will still do damage */
        dam += (GET_WIS_BONUS(ch) + keen_strike_bonus) * (MONK_TYPE(ch) / 2) + 20;
      }
      /* ok, now remove quivering palm */
      affect_from_char(ch, SKILL_QUIVERING_PALM);
    }
  }
  if (affected_by_spell(ch, ABILITY_AFFECT_TRUE_JUDGEMENT))
  {
    int true_judgement_dc = 10 + (CLASS_LEVEL(ch, CLASS_INQUISITOR) / 2) + GET_WIS_BONUS(ch);
    (void)true_judgement_dc; /* DC computed for future use or debugging */
    if (victim == GET_JUDGEMENT_TARGET(ch))
    {
      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "[TRUE-JUDGEMENT] ");
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "[\tRTRUE-JUDGEMENT\tn] ");
      }

      act("$n performs a \tYtrue judgement\tn attack on $N!", ACT_CONDENSE_VALUE, ch, wielded,
          victim, TO_NOTVICT);

      if (!is_immune_death_magic(ch, victim, false) &&
          !savingthrow(ch, victim, SAVING_FORT, 0, CAST_INNATE, CLASS_LEVEL(ch, CLASS_INQUISITOR),
                       NOSCHOOL))
      {
        if (combat_death_knight_survive_execution(ch, victim, DAM_BLUDGEON))
        {
          ch->epic_attack_dodged = TRUE;
          affect_from_char(ch, ABILITY_AFFECT_TRUE_JUDGEMENT);
          return dam;
        }
        act("$N \tRblows up into little pieces\tn as soon as you make contact!", FALSE, ch, wielded,
            victim, TO_CHAR);
        act("You feel your body \tRblow up in to little pieces\tn as $n strikes you!", FALSE, ch,
            wielded, victim, TO_VICT | TO_SLEEP);
        act("You watch as $N's body gets \tRblown into little pieces\tn from $n's attack!", FALSE,
            ch, wielded, victim, TO_NOTVICT);
        dam_killed_vict(ch, victim);
        /* ok, now remove quivering palm */
        affect_from_char(ch, ABILITY_AFFECT_TRUE_JUDGEMENT);
        return dam;
      }
      else
      {
        dam += 1 + GET_WIS_BONUS(ch);
      }
      /* ok, now remove quivering palm */
      affect_from_char(ch, ABILITY_AFFECT_TRUE_JUDGEMENT);
    }
  }
  if (affected_by_spell(ch, SKILL_DEATH_ARROW))
  {
    int deatharrow_dc =
        10 + CLASS_LEVEL(ch, CLASS_ARCANE_ARCHER) + MAX(GET_CHA_BONUS(ch), GET_INT_BONUS(ch));
    if (attack_type == ATTACK_TYPE_RANGED && missile &&
        GET_OBJ_VAL(missile, 0) == AMMO_TYPE_ARROW)
    {
      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "[ARROW OF DEATH] ");
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "[\tRARROW OF DEATH\tn] ");
      }

      act("$n performs an \tDarrow of death\tn attack on $N!", ACT_CONDENSE_VALUE, ch, wielded,
          victim, TO_NOTVICT);

      /* apply death arrow affect, muahahahah */
      if (GET_LEVEL(ch) >= GET_LEVEL(victim) &&
          !is_immune_death_magic(ch, victim, false) &&
          !savingthrow_flatdc(ch, victim, SAVING_FORT, 0, deatharrow_dc,
                             CAST_INNATE, NOSCHOOL, SKILL_DEATH_ARROW))
      {
        if (combat_death_knight_survive_execution(ch, victim, DAM_PUNCTURE))
        {
          ch->epic_attack_dodged = TRUE;
          affect_from_char(ch, SKILL_DEATH_ARROW);
          return dam;
        }
        /*GRAND SLAM!*/
        act("$N \tRstops suddenly, then keels over\tn as soon as $p makes contact!", FALSE, ch,
            missile, victim, TO_CHAR);
        act("You feel your body \tRshut down as you keel over\tn as $p shot from $n makes contact!",
            FALSE, ch, missile, victim, TO_VICT | TO_SLEEP);
        act("You watch as $N \tRstops suddenly then keels over\tn as $p shot from $n makes "
            "contact!",
            FALSE, ch, missile, victim, TO_NOTVICT);
        dam_killed_vict(ch, victim);
        /* ok, now remove death arrow */
        affect_from_char(ch, SKILL_DEATH_ARROW);
        return dam;
      }
      else
      { /* death arrow will still do damage */
        dam += 1 + MAX(GET_CHA_BONUS(ch), GET_INT_BONUS(ch));
      }
      /* ok, now remove death arrow */
      affect_from_char(ch, SKILL_DEATH_ARROW);
    }
  }

  /* Water Whip - monk elemental attack */
  if (affected_by_spell(ch, SKILL_WATER_WHIP))
  {
    if (!wielded || (OBJ_FLAGGED(wielded, ITEM_KI_FOCUS)) || is_monk_weapon(wielded))
    {
      int water_whip_dc = 10 + GET_WIS_BONUS(ch) + (CLASS_LEVEL(ch, CLASS_MONK) / 2);
      (void)water_whip_dc; /* DC computed for future use or debugging */
      int water_dam = dice(4, 6);
      int actual_water_dam;

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "[\tBWATER-WHIP\tn] ");
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "[\tBWATER-WHIP\tn] ");
      }

      act("\tB$n's attack releases a surge of water that strikes $N!\tn", ACT_CONDENSE_VALUE, ch,
          wielded, victim, TO_NOTVICT);

      /* Apply water damage separately to properly check resistances and absorption */
      actual_water_dam = damage(ch, victim, water_dam, SKILL_WATER_WHIP, DAM_WATER, FALSE);

      /* Only apply entangle if the water damage wasn't completely negated */
      if (actual_water_dam > 0)
      {
        /* Reflex save to avoid entangle */
        if (victim &&
            !savingthrow(ch, victim, SAVING_REFL, 0, CAST_INNATE, MONK_TYPE(ch) / 2, NOSCHOOL))
        {
          struct affected_type af_entangle;

          /* Failed save - apply entangle */
          send_to_char(victim, "\tBThe water wraps around you, entangling your movements!\tn\r\n");
          act("\tBThe water wraps around $N, entangling $M!\tn", FALSE, ch, 0, victim, TO_NOTVICT);

          new_affect(&af_entangle);
          af_entangle.spell = SPELL_ENTANGLE;
          af_entangle.duration = 3; /* 3 rounds */
          af_entangle.location = APPLY_AC;
          af_entangle.modifier = -2;
          SET_BIT_AR(af_entangle.bitvector, AFF_ENTANGLED);
          affect_join(victim, &af_entangle, FALSE, FALSE, FALSE, FALSE);
        }
        else
        {
          send_to_char(victim, "You deftly avoid being entangled by the water!\r\n");
        }
      }

      /* Remove the water whip affect */
      affect_from_char(ch, SKILL_WATER_WHIP);
    }
  }

  /* Gong of the Summit - monk elemental attack */
  if (affected_by_spell(ch, SKILL_GONG_OF_SUMMIT))
  {
    if (!wielded || (OBJ_FLAGGED(wielded, ITEM_KI_FOCUS)) || is_monk_weapon(wielded))
    {
      int gong_dc = 10 + GET_WIS_BONUS(ch) + (MONK_TYPE(ch) / 2);
      (void)gong_dc; /* DC computed for future use or debugging */
      int sound_dam = dice(4, 6);
      int actual_sound_dam;

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "[\tYGONG-OF-SUMMIT\tn] ");
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "[\tYGONG-OF-SUMMIT\tn] ");
      }

      act("\tY$n's attack releases a thunderous wave of sound that strikes $N!\tn",
          ACT_CONDENSE_VALUE, ch, wielded, victim, TO_NOTVICT);

      /* Apply sound damage separately to properly check resistances and absorption */
      actual_sound_dam = damage(ch, victim, sound_dam, SKILL_GONG_OF_SUMMIT, DAM_SOUND, FALSE);

      /* Only apply deafness if the sound damage wasn't completely negated */
      if (actual_sound_dam > 0)
      {
        /* Will save to avoid deafness */
        if (victim &&
            !savingthrow(ch, victim, SAVING_WILL, 0, CAST_INNATE, MONK_TYPE(ch) / 2, NOSCHOOL))
        {
          struct affected_type af_deaf;

          /* Failed save - apply deafness */
          send_to_char(victim,
                       "\tYThe thunderous sound overwhelms you, leaving you deafened!\tn\r\n");
          act("\tYThe thunderous sound deafens $N!\tn", FALSE, ch, 0, victim, TO_NOTVICT);

          new_affect(&af_deaf);
          af_deaf.spell = SPELL_BLINDNESS; /* Using blindness spell ID for deafness effect */
          af_deaf.duration = 4;            /* 4 rounds */
          SET_BIT_AR(af_deaf.bitvector, AFF_DEAF);
          affect_join(victim, &af_deaf, FALSE, FALSE, FALSE, FALSE);
        }
        else
        {
          send_to_char(victim, "You steel your mind against the thunderous sound!\r\n");
        }
      }

      /* Remove the gong of the summit affect */
      affect_from_char(ch, SKILL_GONG_OF_SUMMIT);
    }
  }

  /* Fist of Unbroken Air - monk elemental AoE attack */
  if (affected_by_spell(ch, SKILL_FIST_OF_UNBROKEN_AIR))
  {
    if (!wielded || (OBJ_FLAGGED(wielded, ITEM_KI_FOCUS)) || is_monk_weapon(wielded))
    {
      struct fist_air_data fist_data;
      fist_data.perk_rank = get_monk_fist_of_unbroken_air_rank(ch);
      fist_data.monk_level = MONK_TYPE(ch);

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "[\tCFIST-OF-UNBROKEN-AIR\tn] ");
      }

      act("\tC$n unleashes a devastating wave of pure force that explodes outward!\tn",
          ACT_CONDENSE_VALUE, ch, wielded, NULL, TO_ROOM);

      /* AoE damage - affects everyone in the room who isn't grouped or a charmie */
      aoe_effect(ch, SKILL_FIST_OF_UNBROKEN_AIR, fist_air_callback, &fist_data);

      /* Remove the fist of unbroken air affect */
      affect_from_char(ch, SKILL_FIST_OF_UNBROKEN_AIR);
    }
  }

  bool anatomy_bypass=HAS_REAL_FEAT(victim,FEAT_ESSENCE_OF_UNDEATH) &&
    can_sneak_attack_anatomy(ch,victim,TRUE) && epic_third_anatomy(ch,victim,wielded);
  /* impromptu sneak attack */
  if ((attack_type == ATTACK_TYPE_PRIMARY_SNEAK || attack_type == ATTACK_TYPE_OFFHAND_SNEAK) &&
      !(IS_NPC(victim) && victim->monster_fortification && is_immune_to_crits(ch,victim)) &&
      !(IS_NPC(victim) && (victim->monster_amorphous || (victim->monster_incorporeal && !is_using_ghost_touch_weapon(ch)))) &&
      (!HAS_REAL_FEAT(victim,FEAT_ESSENCE_OF_UNDEATH) || anatomy_bypass))
  {
    /* Display why we are sneak attacking */
    send_combat_roll_info(ch, "\tW[IMPROMPTU]\tn");
    send_combat_roll_info(victim, "\tR[IMPROMPTU]\tn");

    sneakdam = dice(HAS_FEAT(ch, FEAT_SNEAK_ATTACK), 6);
    sneakdam += dice(epic_destiny_sneak_dice(ch), 6);

    if (sneakdam)
    {
      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_combat_roll_info(ch, "[\tDSNEAK\tn] ");
      }
    }

    /* Calculate regular sneak attack damage. */
  }

  else if (!(IS_NPC(victim) && (victim->monster_amorphous || (victim->monster_incorporeal && !is_using_ghost_touch_weapon(ch)))) &&
           !(IS_NPC(victim) && victim->monster_fortification && is_immune_to_crits(ch,victim)) &&
           (!HAS_REAL_FEAT(victim,FEAT_ESSENCE_OF_UNDEATH) || anatomy_bypass) &&
           (anatomy_bypass || can_sneak_attack(ch, victim) || (type == TYPE_ATTACK_OF_OPPORTUNITY && !IS_NPC(ch) &&
                                            has_perk(ch, PERK_ROGUE_OPPORTUNIST_2))))
  {
    /* Check for Perfect Kill before calculating sneak attack damage */
    if (!IS_NPC(ch) && can_use_perfect_kill(ch) && can_sneak_attack(ch, victim))
    {
      ch->char_specials.perfect_kill_active = TRUE;
      use_perfect_kill(ch);
      is_critical = TRUE; /* Force critical hit */

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(ch, "\tW[\tMPERFECT KILL!\tW]\tn ");
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_to_char(victim, "\tR[\tMPERFECT KILL!\tR]\tn ");
      }
    }
    else
    {
      ch->char_specials.perfect_kill_active = FALSE;
    }

    /* Display why we are sneak attacking */
    if (show_combat_roll(ch))
    {
      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_combat_roll_info(ch, "\tW[");
        if (type == TYPE_ATTACK_OF_OPPORTUNITY && has_perk(ch, PERK_ROGUE_OPPORTUNIST_2))
          send_combat_roll_info(ch, "OPP");
        if (AFF_FLAGGED(victim, AFF_FLAT_FOOTED))
          send_combat_roll_info(ch, "FF");
        if (!has_dex_bonus_to_ac(ch, victim))
          send_combat_roll_info(ch, "Dx");
        if (is_flanked(ch, victim))
          send_combat_roll_info(ch, "Fk");
        send_combat_roll_info(ch, "]\tn");
      }
    }
    if (show_combat_roll(victim))
    {
      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        send_combat_roll_info(victim, "\tR[");
        if (type == TYPE_ATTACK_OF_OPPORTUNITY && !IS_NPC(ch) &&
            has_perk(ch, PERK_ROGUE_OPPORTUNIST_2))
          send_combat_roll_info(victim, "OPP");
        if (AFF_FLAGGED(victim, AFF_FLAT_FOOTED))
          send_combat_roll_info(victim, "FF");
        if (!has_dex_bonus_to_ac(ch, victim))
          send_combat_roll_info(victim, "Dx");
        if (is_flanked(ch, victim))
          send_combat_roll_info(victim, "Fk");
        send_combat_roll_info(victim, "]\tn");
      }
    }

    /* Base sneak attack from feat */
    sneakdam = dice(HAS_FEAT(ch, FEAT_SNEAK_ATTACK), 6);
    sneakdam += dice(epic_destiny_sneak_dice(ch), 6);

    /* Add sneak attack dice from perks */
    if (!IS_NPC(ch))
    {
      int perk_dice = get_perk_sneak_attack_dice(ch);
      if (perk_dice > 0)
        sneakdam += dice(perk_dice, 6);

      /* Add monk Deadly Precision sneak attack dice */
      int monk_precision_dice = get_monk_deadly_precision_dice(ch);
      if (monk_precision_dice > 0)
        sneakdam += dice(monk_precision_dice, 6);

      /* Add ranged sneak attack flat damage bonus from perks */
      if (attack_type == ATTACK_TYPE_RANGED)
      {
        int ranged_bonus = get_perk_ranged_sneak_attack_bonus(ch);
        if (ranged_bonus > 0)
          sneakdam += ranged_bonus;
      }

      /* Add assassinate bonus if attacking from stealth/hidden */
      if (AFF_FLAGGED(ch, AFF_HIDE) || !CAN_SEE(victim, ch))
      {
        int assassinate_dice = get_perk_assassinate_bonus(ch);
        if (assassinate_dice > 0)
          sneakdam += dice(assassinate_dice, 6);
      }
    }

    if (sneakdam)
    {
      /* Set flag for Raging Defender perk */
      HIT_BY_SNEAK_ATTACK(victim) = TRUE;

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        send_combat_roll_info(ch, "[\tDSNEAK\tn] ");
      }

      /* Apply Bleeding Attack if perk active */
      if (!IS_NPC(ch) && has_perk(ch, PERK_ROGUE_BLEEDING_ATTACK) &&
          !AFF_FLAGGED(victim, AFF_BLEED))
      {
        // int dc = 10 + (GET_LEVEL(ch) / 2) + GET_DEX_BONUS(ch);
        // (void)dc; /* DC computed for future use or debugging */
        int save_result =
            savingthrow(ch, victim, SAVING_FORT, 0, CAST_INNATE, GET_LEVEL(ch), NOSCHOOL);

        if (save_result == FALSE)
        {
          struct affected_type af;
          new_affect(&af);
          af.spell = SKILL_BLEEDING_ATTACK;
          af.duration = 5;
          af.modifier = 1; /* 1d6 per round */
          af.location = APPLY_NONE;
          SET_BIT_AR(af.bitvector, AFF_BLEED);
          legendary_condition_origin(&af, ch);
          affect_to_char(victim, &af);
          send_to_char(victim, "\tRYou begin bleeding from the wound!\tn\r\n");
          send_to_char(ch, "\tWYour strike causes your opponent to bleed!\tn\r\n");
        }
        else
        {
          send_to_char(victim, "You resist the bleeding effect!\r\n");
          send_to_char(ch, "Your opponent resists the bleeding!\r\n");
        }
      }

      /* Apply Crippling Strike if perk active */
      if (!IS_NPC(ch) && has_perk(ch, PERK_ROGUE_CRIPPLING_STRIKE) &&
          !AFF_FLAGGED(victim, AFF_CRIPPLED))
      {
        // int dc = 10 + (GET_LEVEL(ch) / 2) + GET_DEX_BONUS(ch);
        // (void)dc; /* DC computed for future use or debugging */
        int save_result =
            savingthrow(ch, victim, SAVING_FORT, 0, CAST_INNATE, GET_LEVEL(ch), NOSCHOOL);

        if (save_result == FALSE)
        {
          struct affected_type af;
          new_affect(&af);
          af.spell = SKILL_CRIPPLING_STRIKE;
          af.duration = 3;
          af.modifier = 0;
          af.location = APPLY_NONE;
          SET_BIT_AR(af.bitvector, AFF_CRIPPLED);
          affect_to_char(victim, &af);
          send_to_char(victim, "\tRYou feel your movement crippled!\tn\r\n");
          send_to_char(ch, "\tWYour strike cripples your opponent's movement!\tn\r\n");
        }
        else
        {
          send_to_char(victim, "You resist the crippling effect!\r\n");
          send_to_char(ch, "Your opponent resists the crippling!\r\n");
        }
      }

      /* Apply Pressure Point Strike if perk active - 5% chance to stun */
      if (!IS_NPC(ch) && has_monk_pressure_point_strike(ch) &&
          !affected_by_spell(victim, SKILL_PRESSURE_POINT_STRIKE))
      {
        /* 5% chance to trigger */
        if (rand_number(1, 100) <= 5)
        {
          // int dc = 10 + (MONK_TYPE(ch) / 2) + GET_WIS_BONUS(ch);
          // (void)dc; /* DC computed for future use or debugging */
          int save_result =
              savingthrow(ch, victim, SAVING_FORT, 0, CAST_INNATE, MONK_TYPE(ch), NOSCHOOL);

          if (save_result == FALSE)
          {
            struct affected_type af;
            new_affect(&af);

            if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
            {
            }
            else
            {
              send_to_char(ch, "[PRESSURE-POINT] ");
            }

            if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
            {
            }
            else
            {
              send_to_char(victim, "[\tRPRESSURE-POINT\tn] ");
            }

            act("$n strikes a pressure point on $N!", ACT_CONDENSE_VALUE, ch, NULL, victim,
                TO_NOTVICT);

            /* Apply the 1 round stun */
            if (!HAS_FEAT(victim, FEAT_STORM_LORD) && !char_has_mud_event(victim, eSTUNNED))
            {
              attach_mud_event(new_mud_event(eSTUNNED, victim, NULL), 6 * PASSES_PER_SEC);
            }

            /* Apply 4 round cooldown on victim to prevent being pressure pointed again */
            af.spell = SKILL_PRESSURE_POINT_STRIKE;
            af.duration = 4;
            af.modifier = 0;
            af.location = APPLY_NONE;
            affect_to_char(victim, &af);
          }
          else
          {
            if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
            {
            }
            else
            {
              send_to_char(ch, "[\tRpressure point saved\tn] ");
            }

            if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
            {
            }
            else
            {
              send_to_char(victim, "[pressure point \tGsaved\tn] ");
            }
          }
        }
      }
    }
  }

  /* ok we checked has_dex_bonus_to_ac(), if the victim was feinted, then
   remove the feint affect on them now*/
  if (affected_by_spell(victim, SKILL_FEINT))
  {
    affect_from_char(victim, SKILL_FEINT);
  }

  /* Calculate damage for this hit */
  CI_STATE(ch).precision_blocked = FALSE;
  dam += compute_hit_damage(ch, victim, w_type, diceroll, 0, is_critical, attack_type, dam_type);
  if (IS_NPC(ch) && ch->char_specials.monster_charge_active && ch->monster_powerful_charge_die > 0 && ch->monster_powerful_charge_die <= 100)
    dam += dice(1,ch->monster_powerful_charge_die);
  if (IS_NPC(ch) && is_evolution_attack(attack_type)) dam += ch->monster_powerful_blows;
  if(destiny_strike) dam += ch->destiny_champion_strike;
  dam += class_seam_damage(ch, victim, attack_type);
  dam += class_opening_damage(ch, victim);
  dam += final_batch_natural_hit(ch, victim, attack_type);
  if (type == TYPE_ATTACK_OF_OPPORTUNITY && has_teamwork_feat(ch, FEAT_PAIRED_OPPORTUNISTS))
    dam += 2;
  dam += powerful_blow_bonus;     /* ornir is going to yell at me for this :p  -zusuk */
  dam += crushing_blow_bonus;     /* monk crushing blow +4d6 damage */
  dam += void_strike_bonus;       /* monk void strike +8d6 force damage */
  dam += shattering_strike_bonus; /* monk shattering strike +8d8 damage */

  /* Beast Master perk damage bonuses */
  if (!IS_NPC(ch) && IS_NPC(victim))
  {
    struct char_data *companion = NULL;
    struct follow_type *fol;

    /* Check if this is a companion attacking on behalf of its ranger master */
    if (ch->master && !IS_NPC(ch->master))
    {
      /* Primal Avatar: +3d6 damage for the companion */
      if (HAS_FEAT(ch->master, PERK_RANGER_PRIMAL_AVATAR))
      {
        int primal_damage = dice(get_primal_avatar_damage(ch->master), 6);
        dam += primal_damage;
        if (!PRF_FLAGGED(ch->master, PRF_CONDENSED))
          send_to_char(ch->master, "\tW[PRIMAL-AVATAR +%dd6]\tn ",
                       get_primal_avatar_damage(ch->master));
      }

      /* Coordinated Attack: +2d4 when both companion and ranger attack same target */
      if (HAS_FEAT(ch->master, PERK_RANGER_COORDINATED_ATTACK) && FIGHTING(ch->master) == victim)
      {
        int coordinated_damage = dice(get_coordinated_attack_damage(ch->master), 4);
        dam += coordinated_damage;
        if (!PRF_FLAGGED(ch->master, PRF_CONDENSED))
          send_to_char(ch->master, "\tW[COORDINATED-ATTACK +%dd4]\tn ",
                       get_coordinated_attack_damage(ch->master));
      }

      /* Feral Charge: +2d6 on companion's first attack each combat */
      if (HAS_FEAT(ch->master, PERK_RANGER_FERAL_CHARGE) &&
          !char_has_mud_event(ch, eFERAL_CHARGE_USED))
      {
        int feral_damage = dice(2, 6);
        dam += feral_damage;
        if (!PRF_FLAGGED(ch->master, PRF_CONDENSED))
          send_to_char(ch->master, "\tW[FERAL-CHARGE +2d6]\tn ");
        /* Mark that Feral Charge has been used this combat */
        attach_mud_event(new_mud_event(eFERAL_CHARGE_USED, ch, NULL), 1);
      }
    }
    /* Check if this is a ranger with a companion, and the companion is attacking the same target */
    else if (!IS_NPC(ch))
    {
      for (fol = ch->followers; fol; fol = fol->next)
      {
        if (IS_NPC(fol->follower) && MOB_FLAGGED(fol->follower, MOB_C_ANIMAL) &&
            AFF_FLAGGED(fol->follower, AFF_CHARM) && FIGHTING(fol->follower) == victim)
        {
          companion = fol->follower;
          break;
        }
      }

      /* Coordinated Attack: +2d4 when both ranger and companion attack same target */
      if (companion && HAS_FEAT(ch, PERK_RANGER_COORDINATED_ATTACK))
      {
        int coordinated_damage = dice(get_coordinated_attack_damage(ch), 4);
        dam += coordinated_damage;
        if (!PRF_FLAGGED(ch, PRF_CONDENSED))
          send_to_char(ch, "\tW[COORDINATED-ATTACK +%dd4]\tn ", get_coordinated_attack_damage(ch));
      }
    }
  }

  /* This comes after computing the other damage since sneak attack damage
   * is not affected by crit multipliers. */
  dam += sneakdam;

  /* Monk Deadly Precision III: Add bonus critical damage on sneak attack crits */
  if (is_critical && sneakdam > 0 && !IS_NPC(ch))
  {
    int crit_bonus = get_monk_deadly_precision_iii_crit_dice(ch);
    if (crit_bonus > 0)
    {
      int crit_dam = dice(crit_bonus, 6);
      dam += crit_dam;

      if (!PRF_FLAGGED(ch, PRF_CONDENSED))
      {
        send_to_char(ch, "\tW[DEADLY-PRECISION-CRIT]\tn ");
      }
      if (!IS_NPC(victim) && !PRF_FLAGGED(victim, PRF_CONDENSED))
      {
        send_to_char(victim, "\tR[DEADLY-PRECISION-CRIT]\tn ");
      }
    }
  }

  /* Monk Assassinate: Add bonus damage vs stunned/paralyzed targets */
  if (!IS_NPC(ch) && has_monk_assassinate(ch))
  {
    if (char_has_mud_event(victim, eSTUNNED) || AFF_FLAGGED(victim, AFF_STUN) ||
        AFF_FLAGGED(victim, AFF_PARALYZED) || AFF_FLAGGED(victim, AFF_DAZED))
    {
      int assassinate_dam = dice(4, 6);
      dam += assassinate_dam;

      if (!PRF_FLAGGED(ch, PRF_CONDENSED))
      {
        send_to_char(ch, "\tW[ASSASSINATE]\tn ");
      }
      if (!IS_NPC(victim) && !PRF_FLAGGED(victim, PRF_CONDENSED))
      {
        send_to_char(victim, "\tR[ASSASSINATE]\tn ");
      }
    }
  }

  /* Resolve ammunition effects while its transient projectile remains valid. */
  if (attack_type == ATTACK_TYPE_RANGED)
  {
    /* set off imbued arrow! */
    imbued_arrow(ch, victim, missile);
    /* Keep the projectile transient; never put spent ammo into victim loot. */
  }

  /* Melee warding modifies damage. */
  /* once Damage Reduction is ready to launch, this should be removed */
  if ((dam = handle_warding(ch, victim, dam)) == -1)
    return (HIT_MISS);

  int epic_rage_credit = wielded ? 0 : -1;
  if (epic_attack) dam += epic_attack->command_damage;
  /* Apply Damage Reduction - void strike ignores DR */
  if (void_strike_bonus == 0)
  {
    /* Wilderness Warrior: Deadly Hunter - ignore 10 DR vs favored enemies */
    int dr_bypass = 0;
    if (!IS_NPC(ch) && victim && has_perk(ch, PERK_RANGER_DEADLY_HUNTER) &&
        CLASS_LEVEL(ch, CLASS_RANGER))
    {
      if ((!IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, RACE_TYPE_HUMANOID)) ||
          (IS_NPC(victim) && IS_FAV_ENEMY_OF(ch, GET_RACE(victim))))
      {
        dr_bypass = 10;
      }
    }

    if (dr_bypass >= 5) epic_rage_credit = -1;
    if ((dam = apply_damage_reduction_epic(ch, victim, wielded, dam - dr_bypass, FALSE, attack_type,
                                           epic_rage_credit >= 0 ? &epic_rage_credit : NULL, true, true)) ==
        -1)
      return (HIT_MISS); /* This should be changed to something more reasonable */

    dam += dr_bypass; /* Add back the bypassed DR */
  }

  /* ok we are about to do damage() so here we are adding a special counter-attack
               for berserkers that is suppose to fire BEFORE damage is done to vict */
  if (ch != victim && affected_by_spell(victim, SKILL_COME_AND_GET_ME) &&
      affected_by_spell(victim, SKILL_RAGE))
  {
    GET_TOTAL_AOO(victim)
    --; /* free aoo and will be incremented in the function */
    attack_of_opportunity(victim, ch, 0);

    /* dummy check */
    update_pos(ch);
    if (GET_POS(ch) <= POS_INCAP)
      return (HIT_MISS);
  }
  /***** end counter attacks ******/

  /* if the 'type' of hit() requires special handling, do it here */
  switch (type)
  {
    /* More SKILL_ garbage - This needs a better mechanic.  */
  case SKILL_BACKSTAB:
    dam += 4; /* base backstab bonus to damage */
    if (resolve_damage_measured(ch, victim, (dam * backstab_mult(ch)), SKILL_BACKSTAB, dam_type, attack_type, LEG_ORIGIN_NORMAL, NULL, epic_rage_credit,NULL,&native_survival) < 0)
      victim_is_dead = TRUE;
    if (!victim_is_dead && !native_survival && !DEAD(ch) && !ch->epic_attack_dodged)
    {
      int rider = monster_weapon_hit_riders(ch, victim, attack_type, wielded == NULL, is_critical);
      if (rider < 0) return dam;
      if (rider > 0) victim_is_dead = TRUE;
    }
    if (!victim_is_dead && !native_survival && !DEAD(ch) && !ch->epic_attack_dodged && death_knight_hit_packets(ch,victim,attack_type,&native_survival))
      victim_is_dead = TRUE;

    break;
  default:
    /* Here we manage the racial specials, Trelux have claws and can not use weapons. */
    if (GET_RACE(ch) == RACE_TRELUX)
    {
      if (resolve_damage_measured(ch,victim,dam,TYPE_CLAW,dam_type,attack_type,LEG_ORIGIN_NORMAL,NULL,-1,NULL,&native_survival) < 0)
      {
        victim_is_dead = TRUE;
      }
      if (!victim_is_dead && !native_survival && !DEAD(ch) && !ch->epic_attack_dodged)
      {
        int rider = monster_weapon_hit_riders(ch, victim, attack_type, TRUE, is_critical);
        if (rider < 0) return dam;
        if (rider > 0) victim_is_dead = TRUE;
      }
      if (!victim_is_dead && !native_survival && !DEAD(ch) && !ch->epic_attack_dodged && (destiny_strike || epic_destiny_effect_active(ch,1203)))
        epic_destiny_champion_debuff(ch,victim);
      if (!victim_is_dead && !native_survival && !DEAD(ch) && !ch->epic_attack_dodged && death_knight_hit_packets(ch,victim,attack_type,&native_survival))
        victim_is_dead = TRUE;
    }
    else
    {
      /* charging combat maneuver */
      if (AFF_FLAGGED(ch, AFF_CHARGING))
      {
        send_to_char(ch, "You \tYcharge\tn: ");
        send_to_char(victim, "%s \tYcharges\tn toward you: ", PERS(ch, victim));
        act("$n \tYcharges\tn toward $N!", FALSE, ch, NULL, victim, TO_NOTVICT);
      }

      /* So do damage! (We aren't trelux, so do it normally) */
      if (resolve_damage_measured(ch, victim, dam, w_type, dam_type, attack_type, LEG_ORIGIN_NORMAL,
                                  technique, epic_rage_credit,NULL,&native_survival) < 0)
        victim_is_dead = TRUE;
      if(ch->epic_attack_dodged) return HIT_MISS;
      if (!victim_is_dead && !native_survival && !DEAD(ch))
      {
        int rider = monster_weapon_hit_riders(ch, victim, attack_type, wielded == NULL, is_critical);
        if (rider < 0) return dam;
        if (rider > 0) victim_is_dead = TRUE;
      }

      if (!victim_is_dead && !native_survival && !DEAD(ch) && (destiny_strike || epic_destiny_effect_active(ch,1203)))
        epic_destiny_champion_debuff(ch,victim);
      if (!victim_is_dead && !native_survival && !DEAD(ch) && death_knight_hit_packets(ch,victim,attack_type,&native_survival))
        victim_is_dead = TRUE;

      if (!victim_is_dead && !native_survival && !DEAD(ch) && !destiny_strike && !death_strike && type==TYPE_UNDEFINED && ch->epic_attack_depth==1)
      {
        long epic_victim_id=GET_ID(victim);
        epic_second_attack_hit(ch,victim,wielded,attack_type,epic_attack);
        if(find_char(epic_victim_id)!=victim || GET_POS(victim)==POS_DEAD) victim_is_dead=TRUE;
      }

      if (!victim_is_dead && !native_survival && !DEAD(ch) && dam > 0 && wielded &&
          attack_type != ATTACK_TYPE_RANGED && affected_by_spell(ch, AFFECT_THUNDERSTAFF))
      {
        int shock = dice(1, 6);
        if (is_critical && bloodline_affect_bonus(ch, AFFECT_THUNDERSTAFF) >= 9)
          shock += dice(1, 10);
        if (damage(ch, victim, shock, AFFECT_THUNDERSTAFF, DAM_ELECTRIC, attack_type) < 0)
          victim_is_dead = TRUE;
      }

      if (!victim_is_dead && !native_survival && attack_type == ATTACK_TYPE_RANGED && ammo_damage_type > 0 &&
          ammo_damage_type < NUM_DAM_TYPES && ammo_damage_die > 0)
      {
        if (damage(ch, victim, dice(1, MIN(100, ammo_damage_die)), w_type, ammo_damage_type,
                   ATTACK_TYPE_RANGED) < 0)
          victim_is_dead = TRUE;
      }

      if (!victim_is_dead && !native_survival && current_shot && current_shot->extra_projectile &&
          resolve_manyshot_arrow(ch, victim, wielded, w_type, dam_type))
        victim_is_dead = TRUE;

      /* Blackguard: Ravaging Smite - apply bleed on smite good hit */
      if (!victim_is_dead && dam > 0 && !IS_NPC(ch) && has_blackguard_ravaging_smite(ch) &&
          affected_by_spell(ch, SKILL_SMITE_GOOD) && IS_GOOD(victim))
      {
        apply_blackguard_ravaging_smite(ch, victim);
      }

      /* Blackguard: Cruel Momentum - gain stack on kill or critical */
      if (!IS_NPC(ch) && (victim_is_dead || is_critical))
      {
        apply_blackguard_cruel_momentum_stack(ch);
      }

      /* Blackguard: Relentless Assault - extra attack on charge or on kill (1/round) */
      if (!IS_NPC(ch) && has_blackguard_relentless_assault(ch) &&
          can_trigger_relentless_assault(ch))
      {
        bool trigger = FALSE;
        struct char_data *relentless_target = victim;
        if (AFF_FLAGGED(ch, AFF_CHARGING))
          trigger = TRUE;
        else if (victim_is_dead)
        {
          struct char_data *tch = NULL;

          for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
          {
            if (tch == ch || tch == victim)
              continue;
            if (is_player_grouped(tch, ch))
              continue;
            if (!FIGHTING(tch) || !is_player_grouped(FIGHTING(tch), ch))
              continue;

            relentless_target = tch;
            trigger = TRUE;
            break;
          }
        }

        if (trigger)
        {
          trigger_relentless_assault(ch);
          if (relentless_target && IN_ROOM(ch) == IN_ROOM(relentless_target) &&
              GET_POS(ch) > POS_DEAD)
          {
            /* Immediate bonus attack */
            hit(ch, relentless_target, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, FALSE);
          }
        }
      }

      /* Blackguard: Intimidating Smite - Shaken on smite good hits (Will save negates) */
      if (!victim_is_dead && dam > 0 && !IS_NPC(ch) && has_blackguard_intimidating_smite(ch) &&
          affected_by_spell(ch, SKILL_SMITE_GOOD) && IS_GOOD(victim) &&
          !is_immune_fear(ch, victim, TRUE) && !is_immune_mind_affecting(ch, victim, TRUE))
      {
        int bg_level =
            CLASS_LEVEL(ch, CLASS_BLACKGUARD) + CLASS_LEVEL(ch, CLASS_KNIGHT_OF_THE_SKULL);
        int save_mod = affected_by_aura_of_cowardice(victim)
                           ? (-4 - get_blackguard_extra_fear_aura_penalty(victim))
                           : 0;
        if (!savingthrow(ch, victim, SAVING_WILL, save_mod, CAST_INNATE, bg_level, ENCHANTMENT))
        {
          struct affected_type af;
          new_affect(&af);
          af.spell = SKILL_SMITE_GOOD;
          af.duration = MAX(2, (bg_level / 6));
          SET_BIT_AR(af.bitvector, AFF_SHAKEN);
          affect_to_char(victim, &af);
          act("\tDYour profane smite terrifies $N!\tn", FALSE, ch, 0, victim, TO_CHAR);
          act("\tD$n's profane smite terrifies you!\tn", FALSE, ch, 0, victim, TO_VICT | TO_SLEEP);
          act("\tD$n's profane smite terrifies $N!\tn", FALSE, ch, 0, victim, TO_NOTVICT);
        }
      }

      /* Blinding Smite: Blind target on smite evil hits */
      if (!victim_is_dead && dam > 0 && !IS_NPC(ch) && has_paladin_blinding_smite(ch) &&
          affected_by_spell(ch, SKILL_SMITE_EVIL) && IS_EVIL(victim) && can_blind(victim))
      {
        int pal_level = CLASS_LEVEL(ch, CLASS_PALADIN) + CLASS_LEVEL(ch, CLASS_KNIGHT_OF_SOLAMNIA);

        if (!savingthrow(ch, victim, SAVING_WILL, 0, CAST_INNATE, pal_level, NOSCHOOL))
        {
          struct affected_type af;
          new_affect(&af);
          af.spell = SPELL_BLINDNESS;
          af.duration = 2; /* 2 rounds */
          SET_BIT_AR(af.bitvector, AFF_BLIND);
          affect_to_char(victim, &af);

          act("\tWYour righteous strike blinds $N with holy radiance!\tn", FALSE, ch, 0, victim,
              TO_CHAR);
          act("\tW$n's smite blinds you with holy radiance!\tn", FALSE, ch, 0, victim,
              TO_VICT | TO_SLEEP);
          act("\tW$n's smite blinds $N with holy radiance!\tn", FALSE, ch, 0, victim, TO_NOTVICT);
        }
      }

      /* Overwhelming Smite: Knock prone on critical smite evil hits */
      if (!victim_is_dead && dam > 0 && is_critical && !IS_NPC(ch) &&
          has_paladin_overwhelming_smite(ch) && affected_by_spell(ch, SKILL_SMITE_EVIL) &&
          IS_EVIL(victim))
      {
        int pal_level = CLASS_LEVEL(ch, CLASS_PALADIN) + CLASS_LEVEL(ch, CLASS_KNIGHT_OF_SOLAMNIA);

        if (!savingthrow(ch, victim, SAVING_FORT, 0, CAST_INNATE, pal_level, NOSCHOOL))
        {
          if (perform_knockdown(ch, victim, SKILL_SMITE_EVIL, false, true))
          {
            act("\tWYour devastating smite knocks $N to the ground!\tn", FALSE, ch, 0, victim,
                TO_CHAR);
            act("\tW$n's devastating smite knocks you to the ground!\tn", FALSE, ch, 0, victim,
                TO_VICT | TO_SLEEP);
            act("\tW$n's devastating smite knocks $N to the ground!\tn", FALSE, ch, 0, victim,
                TO_NOTVICT);
          }
        }
      }

      if (AFF_FLAGGED(ch, AFF_CHARGING))
      { /* only a single strike */
        affect_from_char(ch, SKILL_CHARGE);
      }
    }

    /* Extra handling for ELDRITCH BLAAAAAAAST */
    if (!native_survival && GET_ELDRITCH_SHAPE(ch) == WARLOCK_HIDEOUS_BLOW)
    {
      int effective_level = GET_WARLOCK_LEVEL(ch);
      act("Your blow crackles with an extra burst of eldritch energy!", FALSE, ch, wielded, victim,
          TO_CHAR);
      act("A boom of eldritch energy hits you from $n's blow.", FALSE, ch, wielded, victim,
          TO_VICT | TO_SLEEP);
      act("A boom of eldritch energy crackles with $n's blow.", FALSE, ch, wielded, victim,
          TO_NOTVICT);
      call_magic(ch, victim, NULL, WARLOCK_ELDRITCH_BLAST, 0, effective_level, CAST_INNATE);
    }
    break;
  }

  /* 20% chance to poison as a trelux. This could be made part of the general poison code, once that is
   * implemented, also, shouldn't they be able to control if they poison or not?  Why not make them envenom
   * their claws before an attack? NOTE: poison bite feat is here as well, generalized damage message */
  if (!victim_is_dead && !native_survival && dam && !rand_number(0, 5))
  {
    if ((GET_RACE(ch) == RACE_TRELUX && is_bare_handed(ch)) || HAS_FEAT(ch, FEAT_POISON_BITE))
    {
      /* We are just using the poison spell for this...Maybe there would be a better way, some unique poison?
       * Note the CAST_INNATE, this removes armor spell failure from the call. */
      act("You inject \tgVenom\tn into $N's wound!", FALSE, ch, wielded, victim, TO_CHAR);
      act("\tgVenom\tn from $n is injected into your wounds!", FALSE, ch, wielded, victim,
          TO_VICT | TO_SLEEP);
      act("\tgVenom\tn from $n is injected into $N's wounds!", FALSE, ch, wielded, victim,
          TO_NOTVICT);
      call_magic(ch, victim, 0, SPELL_POISON, 0, GET_LEVEL(ch), CAST_INNATE);
    }
  }

  /* crippling strike */
  if (sneakdam)
  {
    if (dam && !victim_is_dead && HAS_FEAT(ch, FEAT_CRIPPLING_STRIKE) &&
        !affected_by_spell(victim, SKILL_CRIP_STRIKE))
    {
      new_affect(&af);
      af.spell = SKILL_CRIP_STRIKE;
      af.duration = 10;
      af.location = APPLY_STR;
      af.modifier = -(dice(2, 4));
      affect_to_char(victim, &af);

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        act("Your well placed attack \tTcripples\tn $N!", FALSE, ch, wielded, victim, TO_CHAR);
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        act("A well placed attack from $n \tTcripples\tn you!", FALSE, ch, wielded, victim,
            TO_VICT | TO_SLEEP);
      }

      act("A well placed attack from $n \tTcripples\tn $N!", ACT_CONDENSE_VALUE, ch, wielded,
          victim, TO_NOTVICT);
    }
  }

  if (affected_by_spell(victim, SPELL_STUNNING_BARRIER))
  {
    if (!savingthrow(victim, ch, SAVING_WILL, 0, CASTING_TYPE_ANY, CASTER_LEVEL(victim),
                     CONJURATION))
    {
      new_affect(&af);
      af.spell = SPELL_AFFECT_STUNNING_BARRIER;
      af.duration = 1;
      af.location = APPLY_AC_NEW;
      af.modifier = -4;
      affect_to_char(ch, &af);

      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
      {
      }
      else
      {
        act("$N's stunning barrier stuns you!", FALSE, ch, wielded, victim, TO_CHAR);
      }

      if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CONDENSED))
      {
      }
      else
      {
        act("Your stunning barrier stuns $n!", FALSE, ch, wielded, victim, TO_VICT);
      }

      act("$N's stunning barrier stuns $n!", ACT_CONDENSE_VALUE, ch, wielded, victim, TO_NOTVICT);

      affect_from_char(victim, SPELL_STUNNING_BARRIER);
    }
  }

  /* Battle Cleric Holy Weapon applies to every melee hit, including bare fists.
   * Keep its holy damage separate from physical damage and critical multipliers. */
  if (ch && victim && !victim_is_dead && !native_survival && !IS_NPC(ch) && attack_type != ATTACK_TYPE_RANGED &&
      attack_type != ATTACK_TYPE_PSIONICS && attack_type != ATTACK_TYPE_ELDRITCH_BLAST)
  {
    int holy_damage = get_cleric_total_holy_weapon_bonus(ch);
    if (holy_damage > 0 && damage(ch, victim, holy_damage, TYPE_SPECAB_HOLY, DAM_HOLY, FALSE) < 0)
      victim_is_dead = TRUE;
  }

  /* weapon spells - deprecated, although many weapons still have these.  Weapon Special Abilities supercede
   * this implementation. */
  if (ch && victim && wielded && !victim_is_dead && !native_survival)
    weapon_spells(ch, victim, wielded);

  /* Weapon special abilities that trigger on hit. */
  if (ch && victim && (wielded || using_monk_gloves(ch)) && !victim_is_dead && !native_survival)
    process_weapon_abilities(wielded, ch, victim, ACTMTD_ON_HIT, NULL);
  if (!native_survival && IS_EFREETI(ch))
    damage(ch, victim, dice(2, 6), TYPE_SPECAB_FLAMING, DAM_FIRE, FALSE);

  /* Wilderness Warrior: Whirling Steel - 5% chance per hit for extra attack when dual wielding */
  if (!IS_NPC(ch) && !victim_is_dead && !native_survival && !AFF_FLAGGED(ch, AFF_STAGGERED) &&
      has_perk(ch, PERK_RANGER_WHIRLING_STEEL) && is_dual_wielding(ch) && dice(1, 100) <= 5)
  {
    send_to_char(ch, "\tW[WHIRLING STEEL!]\tn\r\n");
    hit(ch, victim, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, ATTACK_TYPE_PRIMARY);
  }

  /* Wilderness Warrior: Crippling Strike - 5% chance to apply slow on melee hit */
  if (!IS_NPC(ch) && !victim_is_dead && has_perk(ch, PERK_RANGER_CRIPPLING_STRIKE) &&
      attack_type != ATTACK_TYPE_RANGED && !affected_by_spell(victim, SPELL_SLOW) &&
      dice(1, 100) <= 5)
  {
    struct affected_type af;
    new_affect(&af);
    af.spell = SPELL_SLOW;
    af.duration = 3;
    SET_BIT_AR(af.bitvector, AFF_SLOW);
    affect_to_char(victim, &af);
    send_to_char(victim, "\tRYou feel your movements slow down!\tn\r\n");
    send_to_char(ch, "\tW[CRIPPLING STRIKE!]\tn Your strike slows your opponent!\r\n");
    act("$n's strike slows $N's movements!", FALSE, ch, 0, victim, TO_NOTVICT);
  }

  if (!native_survival && is_evolution_attack(attack_type))
  {
    process_evolution_elemental_damage(ch, victim);
    process_evolution_thrash_alignment_damage(ch, victim);
  }

  /* our primitive weapon-poison system, needs some love */
  if (ch && victim && (wielded || missile || IS_TRELUX(ch)) && !victim_is_dead && !native_survival)
    weapon_poison(ch, victim, wielded, missile);

  if (!native_survival && IS_NPC(ch) && MOB_FLAGGED(ch, MOB_ABIL_POISON))
  {
    act("The creature's \tGpoison\tn courses through you.", FALSE, victim, 0, 0, TO_ROOM);
    call_magic(ch, victim, 0, POISON_TYPE_WYVERN, 0, GET_LEVEL(ch), CAST_WEAPON_POISON);
    return dam;
  }

  if (!native_survival && IS_NPC(ch) && MOB_FLAGGED(ch, MOB_ABIL_CORRUPTION) && dice(1, 5) == 1)
  {
    act("The creature's \tDcorruption\tn courses through you.", FALSE, victim, 0, 0, TO_ROOM);
    call_magic(ch, victim, 0, MOB_ABILITY_CORRUPTION, 0, GET_LEVEL(ch), CAST_INNATE);
    return dam;
  }

  /* special weapon (or gloves for monk) procedures.  Need to implement something similar for the new system. */
  if (ch && victim && wielded && !victim_is_dead && !native_survival)
    weapon_special(wielded, ch, hit_msg);
  else if (ch && victim && GET_EQ(ch, WEAR_HANDS) && !victim_is_dead && !native_survival && is_bare_handed(ch))
    weapon_special(GET_EQ(ch, WEAR_HANDS), ch, hit_msg);

  /* vampiric curse will do some minor healing to attacker */
  if (!IS_UNDEAD(victim) && IS_AFFECTED(victim, AFF_VAMPIRIC_CURSE))
  {
    send_to_char(ch, "\tWYou feel slightly better as you land an attack!\r\n");
    GET_HIT(ch) += MIN(GET_MAX_HIT(ch) - GET_HIT(ch), dice(1, 10));
  }

  /* vampiric touch will do some healing to attacker */
  if (dam > 0 && !IS_UNDEAD(victim) && IS_AFFECTED(ch, AFF_VAMPIRIC_TOUCH))
  {
    send_to_char(ch, "\tWYou feel \tRvampiric\tn \tWenergy heal you as you "
                     "land an attack!\r\n");
    GET_HIT(ch) += MIN(GET_MAX_HIT(ch) - GET_HIT(ch), dam);
    REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_VAMPIRIC_TOUCH);
  }

  if (dam > 0) {
    int thorns = final_batch_thorns(ch, victim, attack_type);
    if (thorns > 0 && damage(victim, ch, thorns, SPELL_THORN_BODY, DAM_PUNCTURE, FALSE) < 0)
      return HIT_MISS;
  }

  // damage inflicting shields, like fire shield
  damage_shield_check(ch, victim, attack_type, dam, dam_type);

  if (dam > 0)
  {
    if (affected_by_spell(victim, SPELL_HOSTILE_JUXTAPOSITION))
    {
      send_to_char(victim, "Your hostile juxtaposition defense is triggered.\r\n");
      damage(victim, ch, dam, SPELL_HOSTILE_JUXTAPOSITION, dam_type, attack_type);
      dam = 0;
      affect_from_char(victim, SPELL_HOSTILE_JUXTAPOSITION);
    }
    else if (affected_by_spell(victim, SPELL_HOSTILE_JUXTAPOSITION))
    {
      send_to_char(victim, "Your greater hostile juxtaposition defense is triggered.\r\n");
      damage(victim, ch, dam, SPELL_HOSTILE_JUXTAPOSITION, dam_type, attack_type);
      dam = 0;
      for (af2 = victim->affected; af2; af2 = af2->next)
      {
        if (af2->location == SPELL_GREATER_HOSTILE_JUXTAPOSITION)
        {
          af2->modifier--;
          break;
        }
      }
      if (af2->modifier <= 0)
        affect_from_char(victim, SPELL_GREATER_HOSTILE_JUXTAPOSITION);
    }
  }

  return dam;
}

/* damage inflicting shields, like fire shield */
int damage_shield_check(struct char_data *ch, struct char_data *victim, int attack_type, int dam,
                        int dam_type)
{
  int return_val = 0;
  int energy = 0;
  int save_type = 0;
  int power_resist_bonus = 0;
  int dam_bonus = 0;

  if (attack_type != ATTACK_TYPE_RANGED)
  {
    if (dam && victim && GET_HIT(victim) >= -1 && IS_AFFECTED(victim, AFF_CSHIELD))
    { // cold shield
      return_val = damage(victim, ch, dice(1, 6), SPELL_CSHIELD_DAM, DAM_COLD, attack_type);
    }
    else if (dam && victim && GET_HIT(victim) >= -1 && IS_AFFECTED(victim, AFF_FSHIELD))
    { // fire shield
      return_val = damage(victim, ch, dice(1, 6), SPELL_FSHIELD_DAM, DAM_FIRE, attack_type);
    }
    else if (dam && victim && GET_HIT(victim) >= -1 && IS_AFFECTED(victim, AFF_ESHIELD))
    { // electric shield
      return_val = damage(victim, ch, dice(1, 6), SPELL_ESHIELD_DAM, DAM_ELECTRIC, attack_type);
    }
    else if (dam && victim && GET_HIT(victim) >= -1 && IS_AFFECTED(victim, AFF_ASHIELD))
    { // acid shield
      return_val = damage(victim, ch, dice(2, 6), SPELL_ASHIELD_DAM, DAM_ACID, attack_type);
    }

    /* Frostbite Refrain I: cold damage rider on melee hits while performing */
    if (dam && !IS_NPC(ch) && has_bard_frostbite_refrain(ch))
    {
      int cold_dam = get_bard_frostbite_cold_damage(ch);
      if (cold_dam > 0)
      {
        return_val =
            damage(victim, ch, cold_dam, PERK_BARD_FROSTBITE_REFRAIN_I, DAM_COLD, attack_type);
      }
    }

    if (dam && victim && GET_HIT(victim) >= -1 &&
        (dam_type == DAM_SLICE || dam_type == DAM_PUNCTURE) &&
        affected_by_spell(victim, SPELL_CAUSTIC_BLOOD))
    { // caustic blood
      return_val = call_magic(victim, ch, NULL, AFFECT_CAUSTIC_BLOOD_DAMAGE, 0,
                              CASTER_LEVEL(victim), CAST_SPELL);
    }

    if (dam && victim && GET_HIT(victim) >= -1 &&
        affected_by_spell(victim, PSIONIC_EMPATHIC_FEEDBACK))
    {
      if (!power_resistance(ch, victim, 0))
        if (!is_immune_mind_affecting(ch, victim, 0))
          if (!savingthrow(ch, victim, SAVING_WILL, 0, CAST_SPELL, GET_PSIONIC_LEVEL(ch), 0))
            return_val = damage(
                victim, ch,
                dice(4, get_char_affect_modifier(victim, PSIONIC_EMPATHIC_FEEDBACK, APPLY_SPECIAL)),
                PSIONIC_EMPATHIC_FEEDBACK, DAM_MENTAL, attack_type);
    }
    if (dam && affected_by_spell(victim, PSIONIC_ENERGY_RETORT) &&
        !victim->char_specials.energy_retort_used)
    {
      victim->char_specials.energy_retort_used = true;

      energy = get_char_affect_modifier(victim, PSIONIC_ENERGY_RETORT, APPLY_SPECIAL);
      if (energy == DAM_ELECTRIC || energy == DAM_SOUND)
      {
        GET_DC_BONUS(victim) += 2;
        power_resist_bonus -= 2;
      }

      // let's do this now, because if resisted we don't need to worry about below code.
      if (!power_resistance(victim, ch, power_resist_bonus))
      {
        if (energy == DAM_COLD)
          save_type = SAVING_FORT;
        else
          save_type = SAVING_REFL;

        if (energy == DAM_FIRE || energy == DAM_COLD || energy == DAM_ACID)
          dam_bonus = 4;

        if (savingthrow(victim, ch, save_type, 0, CAST_SPELL, GET_PSIONIC_LEVEL(victim), 0))
        {
          return_val = damage(victim, ch, (dice(4, 6) + dam_bonus) / 2, PSIONIC_ENERGY_RETORT,
                              energy, attack_type);
        }
        else
        {
          return_val = damage(victim, ch, dice(4, 6) + dam_bonus, PSIONIC_ENERGY_RETORT, energy,
                              attack_type);
        }
      }
    }
  }

  return return_val;
}

/* primary function for a single melee attack
   ch -> attacker, victim -> defender
   type -> SKILL_  /  SPELL_  / TYPE_ / etc. (attack of opportunity)
   dam_type -> DAM_FIRE / etc (not used here, passed to dam() function)
   penalty ->  (or bonus)  applied to hitroll, BAB multi-attack for example
   attack_type ->
    #define ATTACK_TYPE_PRIMARY   0
    #define ATTACK_TYPE_OFFHAND   1
    #define ATTACK_TYPE_RANGED    2
    #define ATTACK_TYPE_UNARMED   3
    #define ATTACK_TYPE_TWOHAND   4 //doesn't really serve any purpose?
    #define ATTACK_TYPE_PRIMARY_SNEAK   6  //impromptu sneak attack
    #define ATTACK_TYPE_OFFHAND_SNEAK   7  //impromptu sneak attack
   Attack queue will determine what kind of hit this is. */
#define DAM_MES_LENGTH 20
static int resolve_weapon_hit(struct char_data *ch, struct char_data *victim, int type,
                              int dam_type, int penalty, int attack_type);

/* Drop every shot-local reference before extraction can run callbacks. The
 * final preferred stack becomes the projectile, so it must live through damage
 * resolution, but never remain referenced after that attack has finished. */
static void release_ranged_shot(struct ranged_shot_context *context)
{
  struct obj_data *projectile = context->projectile;
  struct obj_data *extra;
  context->projectile = NULL;
  if (context->extra_projectile == projectile)
    context->extra_projectile = NULL;
  if (last_missile == projectile)
    last_missile = NULL;
  if (projectile)
    extract_obj(projectile);
  /* Extraction callbacks may already have removed the second arrow. Keep its
   * reference tracked until then so forget_ranged_projectile can invalidate it. */
  extra = context->extra_projectile;
  context->extra_projectile = NULL;
  if (last_missile == extra)
    last_missile = NULL;
  if (extra)
    extract_obj(extra);
}

static void finish_thrown_weapon(struct ranged_shot_context *context)
{
  struct char_data *ch = context->attacker;
  /* An individual non-returning weapon is kept, but must be wielded again.
   * Extraction callbacks invalidate throwing_source before it can be reused. */
  if (context->thrown_used && context->throwing_source &&
      GET_OBJ_TYPE(context->throwing_source) == ITEM_WEAPON &&
      !ammunition_is_unlimited(context->throwing_source, NULL))
  {
    struct obj_data *source = context->throwing_source;
    if (source->worn_by == ch)
    {
      obj_to_char(unequip_char(ch, source->worn_on), ch);
      act("$p returns to your inventory; wield it again before throwing it.", FALSE, ch, source,
          NULL, TO_CHAR);
    }
    else if (source->in_obj && source->in_obj->worn_by == ch)
    {
      obj_from_obj(source);
      obj_to_char(source, ch);
    }
  }
}

int hit(struct char_data *ch, struct char_data *victim, int type, int dam_type, int penalty,
        int attack_type)
{
  struct ranged_shot_context context = {ch, NULL, FALSE, current_shot};
  int result;
  long attacker_id;
  bool previous_charge_active;
  if (ch) ch->spell_portent_half_critical = FALSE;
  if (ch && IS_NPC(ch) && ch->monster_sunlight_powerless && IN_ROOM(ch)!=NOWHERE && IN_SUNLIGHT(ch)) return HIT_MISS;
  if (ch && affected_by_spell(ch, PSIONIC_CRYSTALLINE_BONDS)) return HIT_MISS;
  if (!class_reaction_allow_hit()) return HIT_MISS;
  if (!ch || !victim || IN_ROOM(ch) == NOWHERE || IN_ROOM(ch) != IN_ROOM(victim))
    return HIT_MISS;
  {
    struct affected_type *af;
    for (af=ch->affected; af && af->spell!=AFFECT_MONSTER_CONTAINED; af=af->next) {}
    if (af && af->epic_source!=GET_ID(victim))
    { send_to_char(ch,"You can only attack the creature containing you.\r\n"); return HIT_MISS; }
    for (af=victim->affected; af && af->spell!=AFFECT_MONSTER_CONTAINED; af=af->next) {}
    if (af && af->epic_source!=GET_ID(ch))
    { send_to_char(ch,"You cannot reach that creature inside its captor.\r\n"); return HIT_MISS; }
  }
  if (attack_type == ATTACK_TYPE_RANGED && THROWING(ch))
  {
    struct obj_data *weapon;
    context.throwing_source = get_throwing_source(ch);
    weapon = make_thrown_weapon_profile(context.throwing_source, &context.throwing_profile);
    if (!weapon || !context.throwing_source)
      return HIT_MISS;
    context.thrown = TRUE;
    context.throwing_profile = *weapon;
  }
  context.manyshot = attack_type == ATTACK_TYPE_RANGED && ch->char_specials.manyshot_pending &&
                     manyshot_ready(ch, get_wielded(ch, ATTACK_TYPE_RANGED));
  ch->char_specials.manyshot_pending = FALSE;
  current_shot = &context;
  attacker_id = GET_ID(ch);
  long saved_opening = CI_STATE(ch).opening_attack_target;
  CI_STATE(ch).opening_attack_target = 0;
  ch->epic_attack_depth++;
  previous_charge_active=ch->char_specials.monster_charge_active;
  ch->char_specials.monster_charge_active=IS_NPC(ch) && attack_type!=ATTACK_TYPE_RANGED && ch->char_specials.monster_charge_pending;
  if (ch->char_specials.monster_charge_active) ch->char_specials.monster_charge_pending=FALSE;
  result = resolve_weapon_hit(ch, victim, type, dam_type, penalty, attack_type);
  if (find_char(attacker_id) == ch)
  {
    struct affected_type *inside;
    for (inside=ch->affected; inside && inside->spell!=AFFECT_MONSTER_CONTAINED; inside=inside->next) {}
    if (inside && inside->specific==2 && result>0 &&
        find_char(inside->epic_source)==victim && attack_type!=ATTACK_TYPE_RANGED &&
        (dam_type==DAM_SLICE || dam_type==DAM_PUNCTURE))
    {
      struct obj_data *weapon=get_wielded(ch,attack_type);
      if (weapon && is_using_light_weapon(ch,weapon))
      {
        inside->epic_cl+=result;
        if (inside->epic_cl>=MAX(1,GET_MAX_HIT(victim)/10))
        {
          victim->char_specials.monster_swallow_wound_heal_target=MIN(GET_MAX_HIT(victim),GET_HIT(victim)+inside->epic_cl);
          affect_remove(ch,inside);
          send_to_char(ch,"You cut your way out!\r\n");
        }
      }
    }
    ch->char_specials.monster_charge_active=previous_charge_active;
    ch->epic_attack_depth--;
    CI_STATE(ch).opening_attack_target = saved_opening;
    ch->epic_prechecked_victim = 0;
    finish_thrown_weapon(&context);
  }
  /* All fired projectiles are spent, including misses, deflections and Manyshot.
   * Unlimited/Returning preserve the supply, not a collectible shot object. */
  release_ranged_shot(&context);
  current_shot = context.previous;
  last_missile = current_shot ? current_shot->projectile : NULL;
  return result;
}

static int resolve_weapon_hit(struct char_data *ch, struct char_data *victim, int type,
                              int dam_type, int penalty, int attack_type)
{
  int w_type = 0,                             /* Weapon type? */
      victim_ac = 0,                          /* Target's AC, from compute_ac(). */
      calc_bab = penalty,                     /* ch's base attack bonus for the attack. */
      diceroll = 0,                           /* Natural d20 attack roll. */
      modified_diceroll = 0,                  /* d20 plus roll-stage attack bonuses. */
      weapon_training_bonus = 0, can_hit = 0, /* ch successfully hit? */
      dam = 0;                                /* Damage for the attack, with mods. */

  struct affected_type af = {0};

  bool is_critical = FALSE;
  struct legendary_attack technique = {0};
  struct epic_second_attack epic_attack = {0};

  char buf[DAM_MES_LENGTH] = {'\0'}; /* Damage message buffers. */
  char buf1[DAM_MES_LENGTH] = {'\0'};

  bool same_room = FALSE; /* Is the victim in the same room as ch? */

  struct obj_data *ammo_pouch = GET_EQ(ch, WEAR_AMMO_POUCH); /* For ranged combat. */
  struct obj_data *missile = NULL;                           /* For ranged combat. */

  if (!ch || !victim || IN_ROOM(ch) == NOWHERE || IN_ROOM(ch) != IN_ROOM(victim))
    return (HIT_MISS); /* All attacks require a target in the same room. */

  if (!class_reaction_active() &&
      (AFF_FLAGGED(ch, AFF_STAGGERED) || !is_action_available(ch, atMOVE, FALSE)) &&
      GET_ATTACKS_THIS_ROUND(ch) >= 1)
    return (HIT_MISS);

  if (attack_type == ATTACK_TYPE_RANGED &&
      is_throwing_weapon(ch, get_wielded(ch, ATTACK_TYPE_RANGED)) &&
      !throwing_allows_full_attack(ch) && GET_ATTACKS_THIS_ROUND(ch) >= 1)
    return HIT_MISS;

  GET_ATTACKS_THIS_ROUND(ch)++;

  struct obj_data *wielded =
      get_wielded(ch, attack_type); /* Wielded weapon for this hand (uses offhand) */
  /*if (GET_EQ(ch, WEAR_WIELD_2H) && attack_type != ATTACK_TYPE_RANGED)
            attack_type = ATTACK_TYPE_TWOHAND;*/
  if (IS_WILDSHAPED(ch) || IS_MORPHED(ch))
    wielded = NULL;

  /* First - check the attack queue.  If we have a queued attack, dispatch!
              The attack queue should be more tightly integrated into the combat system.  Basically,
              if there is no attack queued up, we perform the default: A standard melee attack.
              The parameter 'penalty' allows an external procedure to call hit with a to hit modifier
              of some kind - This need not be a penalty, but can rather be a bonus (due to a charge or some
              other buff or situation.)  It is not hit()'s job to determine these bonuses.' */
  if (!class_reaction_active() && pending_attacks(ch))
  {
    /* Dequeue the pending attack action.*/
    struct attack_action_data *attack = dequeue_attack(GET_ATTACK_QUEUE(ch));
    /* Execute the proper function pointer for that attack action. Notice the painfully bogus
                  parameters.  Needs improvement. */
    ((*attack_actions[attack->attack_type])(ch, attack->argument, -1, -1));
    /* Currently no way to get a result from these kinds of actions, so return something bogus.
                  Needs improvement. */
    return (HIT_RESULT_ACTION);
  }

  /* Enforce formation before consuming ammo, rolling attacks or starting combat. */
  if (!formation_allows_attack(
          ch, IS_NPC(ch) && MOB_FLAGGED(ch, MOB_RANGED_ATTACK) ? ATTACK_TYPE_RANGED : attack_type,
          wielded))
  {
    if (!IS_NPC(ch) && GET_ATTACKS_THIS_ROUND(ch) == 1)
      send_to_char(ch, "You cannot use that attack from the %s row.\r\n",
                   formation_row_name(get_formation_row(ch)));
    return HIT_MISS;
  }
  if (attack_type != ATTACK_TYPE_RANGED && attack_type != ATTACK_TYPE_PSIONICS &&
      attack_type != ATTACK_TYPE_ELDRITCH_BLAST && IS_NPC(ch) &&
      !MOB_FLAGGED(ch, MOB_RANGED_ATTACK) && !formation_can_melee_target(ch, victim))
  {
    struct char_data *target;
    /* An opportunity attack cannot be redirected onto a different ally. */
    if (type == TYPE_ATTACK_OF_OPPORTUNITY)
      return HIT_MISS;
    target = formation_melee_target(ch, victim);
    if (!target)
      return HIT_MISS;
    if (FIGHTING(ch) == victim)
      FIGHTING(ch) = target;
    victim = target;
  }
  victim->preserve_organs_procced = FALSE;

  /* hitting pets:  some protection from a toggle if you like */
  if (victim->master == ch)
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CAREFUL_PET))
    {
      send_to_char(ch, "That's one of your followers...  turn off your careful pet toggle to "
                       "attack that target...\r\n");
      return (HIT_MISS);
    }
  }
  if (ch->master == victim)
  {
    if (!IS_NPC(victim) && PRF_FLAGGED(victim, PRF_CAREFUL_PET))
    {
      stop_fighting(ch);
      return (HIT_MISS);
    }
  }
  /* end careful pet */

  /* if we come into the hit() function anticipating a ranged attack, we are
   examining obvious cases where the attack will fail */
  if (attack_type == ATTACK_TYPE_RANGED)
  {
    if (current_shot->thrown)
    {
      missile = current_shot->throwing_source;
      if (!missile)
        return HIT_MISS;
    }
    else
    {
      if (!ammo_pouch || !has_ammo_in_pouch(ch, wielded, FALSE))
      {
        send_to_char(ch, "You have no ammo!\r\n");
        return HIT_MISS;
      }
      missile = ammo_pouch->contains;
    }
    last_missile = missile;

    /* reloading type of weapons, such as crossbows */
    if (is_reloading_weapon(ch, wielded, TRUE))
    {
      if (!weapon_is_loaded(ch, wielded, FALSE))
      {
        FIRING(ch) = FALSE;
        return (HIT_NEED_RELOAD);
      }
    }
  }

  /* Activate any scripts on this mob OR PLAYER. */
  fight_mtrigger(ch); // fight trig
  /* If the mob can't fight, just return an automatic miss. */
  if (!MOB_CAN_FIGHT(ch))
  { /* this mob can't hit */
    send_to_char(ch, "But you can't perform a normal melee attack routine!\r\n");
    return (HIT_MISS);
  }
  /* ^^ So this means that non fighting mobs with a fight trigger get their fight
    trigger executed if they are ever 'ch' in a run of perform_violence.  Ok.*/

  /* If this is a melee attack, check if the target and the aggressor are in
    the same room. */
  if (attack_type != ATTACK_TYPE_RANGED && IN_ROOM(ch) != IN_ROOM(victim))
  {
    /* Not in the same room, so stop fighting. */
    if (FIGHTING(ch) && FIGHTING(ch) == victim)
    {
      stop_fighting(ch);
    }
    /* Automatic miss. */
    return (HIT_MISS);
  }
  else if (IN_ROOM(ch) == IN_ROOM(victim))
    same_room = TRUE; /* ch and victim are in the same room, great. */

  /* Make sure that ch and victim have an updated position. */
  update_pos(ch);
  update_pos(victim);

  /* If ch is dead (or worse) or victim is dead (or worse), return an automatic miss. */
  if (GET_POS(ch) <= POS_DEAD || GET_POS(victim) <= POS_DEAD)
    return (HIT_MISS);

  // added these two checks in case totaldefense is successful on opening attack -zusuk
  if (ch->nr != real_mobile(DG_CASTER_PROXY) && ch != victim &&
      ROOM_FLAGGED(IN_ROOM(ch), ROOM_PEACEFUL))
  {
    send_to_char(ch, "This room just has such a peaceful, easy feeling...\r\n");
    stop_fighting(ch);
    return (HIT_MISS);
  }

  /* ranged attack and victim in peace room */
  if (ROOM_FLAGGED(IN_ROOM(victim), ROOM_PEACEFUL))
  {
    send_to_char(ch, "That room just has such a peaceful, easy feeling...\r\n");
    stop_fighting(ch);
    return (HIT_MISS);
  }

  /* single file rooms restriction */
  if (!FIGHTING(ch))
  {
    if (ROOM_FLAGGED(ch->in_room, ROOM_SINGLEFILE) &&
        (ch->next_in_room != victim && victim->next_in_room != ch))
      return (HIT_MISS);
  }

  /* Here is where we start fighting, if we were not fighting before. */
  if (victim != ch)
  {
    if (same_room && GET_POS(ch) > POS_STUNNED && (FIGHTING(ch) == NULL)) // ch -> vict
      set_fighting(ch, victim); /* Start fighting in one direction. */
                                // vict -> ch
    if (GET_POS(victim) > POS_STUNNED && (FIGHTING(victim) == NULL))
    {
      if (same_room)
      {
        /* Activate spell shield if being attacked by non-group member and non-charmie */
        if (!IS_NPC(victim) && has_arcane_perk(victim, PERK_WIZARD_SPELL_SHIELD))
        {
          bool is_enemy = TRUE;
          /* Check if attacker is a group member */
          if (GROUP(ch) && GROUP(victim) && GROUP(ch) == GROUP(victim))
            is_enemy = FALSE;
          /* Check if attacker is victim's charmie */
          if (IS_NPC(ch) && AFF_FLAGGED(ch, AFF_CHARM) && ch->master == victim)
            is_enemy = FALSE;

          if (is_enemy)
            activate_spell_shield(victim);
        }

        set_fighting(victim, ch); /* Start fighting in the other direction. */
      }
      if (MOB_FLAGGED(victim, MOB_MEMORY) && !IS_NPC(ch))
        remember(victim, ch); /* If I am a mob with memory, remember the bastard. */
    }
  }

  if (!combat_attack_in_range(ch, victim, attack_type, wielded))
  {
    if (!IS_NPC(ch) && GET_ATTACKS_THIS_ROUND(ch) == 1)
      send_to_char(ch, "Your opponent is %d feet away. Use advance to close the distance.\r\n",
                   combat_distance(ch, victim));
    return HIT_MISS;
  }

  if (attack_type != ATTACK_TYPE_RANGED && AFF_FLAGGED(victim, AFF_REPULSION))
  {
    if (find_in_list(ch, victim->char_specials.repulse_blacklist) == NULL)
    {
      return (HIT_MISS);
    }
    else if (find_in_list(ch, victim->char_specials.repulse_blacklist) == NULL &&
             find_in_list(ch, victim->char_specials.repulse_whitelist) == NULL)
    {
      // We haven't checked if this person is repulsing us yet. Do the check!
      if (savingthrow(victim, ch, SAVING_WILL, 0, CAST_SPELL, CASTER_LEVEL(victim), ABJURATION))
      {
        add_to_list(ch, victim->char_specials.repulse_whitelist);
      }
      else
      {
        add_to_list(ch, victim->char_specials.repulse_blacklist);
        act("$N bounces off of your bubble of repulsion.", FALSE, victim, wielded, ch, TO_CHAR);
        act("You bounce off of $n's bubble of repulsion.", FALSE, victim, wielded, ch, TO_VICT);
        act("$N bounces off of $n's field of repulsion.", FALSE, victim, wielded, ch, TO_ROOM);
        return (HIT_MISS);
      }
    }
  }

  /* At this point, ch should be fighting vict and vice versa, unless ch and vict
    are in different rooms and this is a ranged attack. */

  // determine weapon type, potentially a deprecated function
  w_type = determine_weapon_type(ch, victim, wielded, attack_type);
  if (type == TYPE_BITE)
    w_type = TYPE_BITE;
  /* some ranged attack handling */
  if (attack_type == ATTACK_TYPE_RANGED)
  {
    current_shot->unlimited = ammunition_is_unlimited(missile, wielded);
    missile = take_ammo_projectile(missile, wielded);
    current_shot->projectile = missile;
    current_shot->thrown_used = current_shot->thrown;
    last_missile = missile;
    if (current_shot->manyshot && !has_ammo_in_pouch(ch, wielded, TRUE))
      current_shot->manyshot = FALSE;
    if (current_shot->manyshot)
    {
      struct obj_data *extra = ammo_pouch->contains;
      current_shot->extra_unlimited = ammunition_is_unlimited(extra, wielded);
      current_shot->extra_projectile = take_ammo_projectile(extra, wielded);
      if (current_shot->extra_projectile)
      {
        send_to_char(ch, "Manyshot: you fire two arrows with your first bow attack!\r\n");
        act("$n fires two arrows at once!", FALSE, ch, wielded, victim, TO_ROOM);
      }
    }
    /* if this was a weapon that was loaded, unload */
    if (wielded && is_reloading_weapon(ch, wielded, TRUE) && GET_OBJ_VAL(wielded, 5) > 0)
      GET_OBJ_VAL(wielded, 5)
    --;

    /* we are checking here for spec procs associated with arrows */
#define WARBOW_VNUM 132115
    if (is_wearing(ch, WARBOW_VNUM) && !rand_number(0, 10))
    {
      act("$p\tw \tWsparks with power\tw as it is fired toward $N!\tn", FALSE, ch, wielded, victim,
          TO_CHAR);
      act("$p\tw used by $n \tWsparks with power\tw as it is fired toward you!\tn", FALSE, ch,
          wielded, victim, TO_VICT);
      act("$p\tw used by $n \tWsparks with power\tw as it is fired toward $N!\tn", FALSE, ch,
          wielded, victim, TO_ROOM);

      dam += dice(14, 5);
    }
#undef WARBOW_VNUM
  }

  /* Get the important numbers : ch's Attack bonus and victim's AC
   * attack rolls: 1 = stumble, 20 = hit, also check for threat-range for criticals */
  bool weapon_defense = wielded &&
      (GET_OBJ_TYPE(wielded) == ITEM_WEAPON || GET_OBJ_TYPE(wielded) == ITEM_FIREWEAPON) &&
      (type == TYPE_UNDEFINED || type == TYPE_ATTACK_OF_OPPORTUNITY || type == SKILL_BACKSTAB) &&
      attack_type != ATTACK_TYPE_PSIONICS && attack_type != ATTACK_TYPE_ELDRITCH_BLAST;
  victim_ac = compute_armor_class_with_decoy(
      ch, victim, FALSE, MODE_ARMOR_CLASS_NORMAL,
      wielded &&
          (GET_OBJ_TYPE(wielded) == ITEM_WEAPON || GET_OBJ_TYPE(wielded) == ITEM_FIREWEAPON) &&
          (type == TYPE_UNDEFINED || type == TYPE_ATTACK_OF_OPPORTUNITY) &&
          attack_type != ATTACK_TYPE_PSIONICS && attack_type != ATTACK_TYPE_ELDRITCH_BLAST,
      weapon_defense);

  (void)class_opening_begin(ch, victim, type, attack_type);

  switch (attack_type)
  {
  case ATTACK_TYPE_OFFHAND: /*fallthrough*/ /* secondary or 'off' hand */
  case ATTACK_TYPE_OFFHAND_SNEAK:           /* impromptu */
    if (!wielded)
    {
      calc_bab += compute_attack_bonus(ch, victim, ATTACK_TYPE_UNARMED);
    }
    else
    {
      calc_bab += compute_attack_bonus(ch, victim, attack_type);
    }
    break;

  case ATTACK_TYPE_RANGED: /* ranged weapon */
    calc_bab += compute_attack_bonus(ch, victim, attack_type);
    break;

  case ATTACK_TYPE_TWOHAND: /* two handed weapon */
    calc_bab += compute_attack_bonus(ch, victim, attack_type);
    break;

  case ATTACK_TYPE_PRIMARY: /* primary hand and default */ /*fallthrough*/
  case ATTACK_TYPE_PRIMARY_SNEAK: /* impromptu */          /*fallthrough*/
  default:
    if (!wielded)
      calc_bab += compute_attack_bonus(ch, victim, ATTACK_TYPE_UNARMED);
    else
    {
      calc_bab += compute_attack_bonus(ch, victim, attack_type);
    }
    break;
  }

  calc_bab += epic_second_attack_begin(ch, type, attack_type, &epic_attack);


  /* Dark Revelation: +2 to hit against lored target */
  if (!IS_NPC(ch) && IS_NPC(victim) && ch->char_specials.dark_revelation_mob_rnum != NOBODY &&
      ch->char_specials.dark_revelation_mob_rnum == GET_MOB_RNUM(victim) &&
      !ch->char_specials.dark_revelation_used)
  {
    calc_bab += 2;
  }

  if (type == TYPE_ATTACK_OF_OPPORTUNITY)
  {
    if (HAS_FEAT(victim, FEAT_MOBILITY) && has_dex_bonus_to_ac(ch, victim))
      victim_ac += 4;
    if (HAS_FEAT(victim, FEAT_ENHANCED_MOBILITY) && has_dex_bonus_to_ac(ch, victim))
      victim_ac += 4;
    /* Tactical Fighter perk: Mobility I */
    if (has_dex_bonus_to_ac(ch, victim))
      victim_ac += 2 * get_perk_rank(victim, PERK_FIGHTER_MOBILITY_1, CLASS_WARRIOR);
    /* Shadow Scout perk: Uncanny Dodge II */
    if (!IS_NPC(victim))
      victim_ac += get_uncanny_dodge_aoo_ac_bonus(victim);
    if (has_teamwork_feat(ch, FEAT_PAIRED_OPPORTUNISTS))
      victim_ac -= 4;
    send_combat_roll_info(ch, "\tW[\tRAOO\tW]\tn");
    send_combat_roll_info(victim, "\tW[\tRAOO\tW]\tn");
  }

  if ((type == TYPE_UNDEFINED || type == TYPE_ATTACK_OF_OPPORTUNITY) &&
      attack_type != ATTACK_TYPE_PSIONICS && attack_type != ATTACK_TYPE_ELDRITCH_BLAST)
  {
    int technique_bonus = legendary_technique_attack(ch, victim, wielded, &technique);
    if (wielded &&
        (GET_OBJ_TYPE(wielded) == ITEM_WEAPON || GET_OBJ_TYPE(wielded) == ITEM_FIREWEAPON))
      (void)legendary_signature_dodge(victim, true);
    calc_bab += MIN(technique_bonus, MAX(0, get_attack_bonus_cap(ch) - calc_bab));
  }
  diceroll = bloodline_conviction_roll(ch, d20(ch), BLOODLINE_ROLL_ATTACK);
  weapon_training_bonus = HAS_FEAT(ch, FEAT_WEAPON_TRAINING);
  modified_diceroll = diceroll + weapon_training_bonus;

  if (is_critical_hit(ch, wielded, diceroll, calc_bab, victim_ac, victim, FALSE) &&
      !IS_IMMUNE_CRITS(ch, victim))
  {
    can_hit = TRUE;
    is_critical = !final_batch_cancel_critical(ch);
    /* old critical message was here -zusuk */
  }
  else if (diceroll == 20)
  { /*auto hit, not critical though*/
    can_hit = TRUE;
  }
  else if (!AWAKE(victim))
  {
    send_combat_roll_info(ch, "\tW[down!]\tn");
    send_combat_roll_info(victim, "\tR[down!]\tn");
    can_hit = TRUE;
  }
  else if (diceroll == 1)
  {
    send_combat_roll_info(ch, "[stum!]");
    send_combat_roll_info(victim, "[stum!]");
    can_hit = FALSE;
  }
  else
  {
    can_hit = ((calc_bab + modified_diceroll) >= victim_ac);
  }
  if (show_combat_roll(ch))
  {
    if (weapon_training_bonus)
      snprintf(buf1, sizeof(buf1), "\tW[R:%2d+%d]\tn", diceroll, weapon_training_bonus);
    else
      snprintf(buf1, sizeof(buf1), "\tW[R:%2d]\tn", diceroll);
    snprintf(buf, sizeof(buf), "%7s", buf1);
    send_combat_roll_info(ch, "%s", buf);
    if (attack_type == ATTACK_TYPE_RANGED && !ch->char_specials.ranged_touch_roll)
      show_ranged_attack_details(ch, victim, wielded, TRUE);
  }
  if (show_combat_roll(victim))
  {
    if (weapon_training_bonus)
      snprintf(buf1, sizeof(buf1), "\tR[R:%2d+%d]\tn", diceroll, weapon_training_bonus);
    else
      snprintf(buf1, sizeof(buf1), "\tR[R:%2d]\tn", diceroll);
    snprintf(buf, sizeof(buf), "%7s", buf1);
    send_combat_roll_info(victim, "%s", buf);
  }

  if (DEBUGMODE)
  {
    send_to_char(ch, "\tc{T:%d+", calc_bab);
    send_to_char(ch, "D:%d", diceroll);
    if (weapon_training_bonus)
      send_to_char(ch, "+WT:%d", weapon_training_bonus);
    send_to_char(ch, ">=");
    send_to_char(ch, "AC:%d}\tn", victim_ac);
  }

  /* Total Defense calculation -
   * This only applies if the victim is in totaldefense mode and is based on
   * the totaldefense 'skill'.  You can not totaldefense if you are casting and you have
   * a number of totaldefense attempts equal to the attacks granted by your BAB. */
  int total_defense_DC = calc_bab + modified_diceroll;
  int total_defense_attempt = 0;
  if (!class_reaction_active() && !IS_NPC(victim) && compute_ability(victim, ABILITY_TOTAL_DEFENSE) && TOTAL_DEFENSE(victim) &&
      AFF_FLAGGED(victim, AFF_TOTAL_DEFENSE) && !IS_CASTING(victim) &&
      GET_POS(victim) >= POS_SITTING && attack_type != ATTACK_TYPE_RANGED && !is_critical)
  {
    /* -2 penalty to totaldefense attempts if you are sitting, basically.  You will never ever
     * get here if you are in a lower position than sitting, so the 'less than' is
     * redundant. */
    if (GET_POS(victim) <= POS_SITTING)
      total_defense_DC += 2;

    if (!(total_defense_attempt = skill_check(victim, ABILITY_TOTAL_DEFENSE, total_defense_DC)))
    {
      send_to_char(victim, "You failed to \tcdefend\tn yourself from the attack from %s!  ",
                   PERS(ch, victim));
    }
    else if ((total_defense_attempt + (2 * HAS_FEAT(victim, FEAT_RIPOSTE))) >= 10)
    {
      /* We can riposte, as the 'skill check' was 10 or more higher than the DC. */
      send_to_char(victim, "You deftly \tcriposte the attack\tn from %s!\r\n", PERS(ch, victim));
      send_to_char(ch, "%s \tCdefends\tn from your attack and counterattacks!\r\n",
                   PERS(victim, ch));
      act("$N \tDdefends\tn from an attack from $n!", FALSE, ch, 0, victim, TO_NOTVICT);

      /* fire any parry specs we might have */
      struct obj_data *opp_wpn = get_wielded(victim, ATTACK_TYPE_PRIMARY);
      if (opp_wpn && !rand_number(0, 3))
      {
        int (*name)(struct char_data *victim, void *me, int cmd, const char *argument);
        name = obj_index[GET_OBJ_RNUM(opp_wpn)].func;
        if (name)
          (name)(victim, opp_wpn, 0, "parry");
      }

      /* Encapsulate this?  We need better control of 'hit()s' */
      hit(victim, ch, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, attack_type);
      TOTAL_DEFENSE(victim)
      --;
      return (HIT_MISS);
    }
    else
    {
      send_to_char(victim, "You \tcdefend\tn yourself from the attack from %s!\r\n",
                   PERS(ch, victim));
      send_to_char(ch, "%s \tCdefends\tn from your attack!\r\n", PERS(victim, ch));
      act("$N \tDdefends\tn from an attack from $n!", FALSE, ch, 0, victim, TO_NOTVICT);
      TOTAL_DEFENSE(victim)
      --;

      /* fire any parry specs we might have */
      struct obj_data *opp_wpn = get_wielded(victim, ATTACK_TYPE_PRIMARY);
      if (opp_wpn && !rand_number(0, 3))
      {
        int (*name)(struct char_data *victim, void *me, int cmd, const char *argument);
        name = obj_index[GET_OBJ_RNUM(opp_wpn)].func;
        if (name)
          (name)(victim, opp_wpn, 0, "parry");
      }

      return (HIT_MISS);
    }
  } /* End of totaldefense */

  if (attack_type != ATTACK_TYPE_RANGED && is_immaterial(ch) && AFF_FLAGGED(victim, AFF_WIND_WALL))
  {
    act("You are unable to get close enough to $N to complete your attack.", FALSE, ch, 0, victim,
        TO_CHAR);
    act("$n is unable to get close enough to You to complete $s attack.", FALSE, ch, 0, victim,
        TO_VICT);
    act("$n is unable to get close enough to $N to complete $s attack.", FALSE, ch, 0, victim,
        TO_NOTVICT);

    return (HIT_MISS);
  }

  /* Once per round when your mount is hit in combat, you may attempt a Ride
   * check (as an immediate action) to negate the hit. The hit is negated if
   * your Ride check result is greater than the opponent's attack roll.*/
  if (RIDING(victim) && HAS_FEAT(victim, FEAT_MOUNTED_COMBAT) && MOUNTED_BLOCKS_LEFT(victim) > 0)
  {
    int mounted_block_dc = calc_bab + modified_diceroll;
    int mounted_block_bonus = compute_ability(victim, ABILITY_RIDE) + d20(victim);
    if (mounted_block_dc <= mounted_block_bonus)
    {
      send_to_char(victim, "You \tcmaneuver %s to block\tn the attack from %s!\r\n",
                   PERS(RIDING(victim), victim), PERS(ch, victim));
      send_to_char(ch, "%s \tCmaneuvers %s to block\tn your attack!\r\n", PERS(victim, ch),
                   PERS(RIDING(victim), ch));
      act("$N \tDmaneuvers $S mount to block\tn an attack from $n!", FALSE, ch, 0, victim,
          TO_NOTVICT);
      MOUNTED_BLOCKS_LEFT(victim)
      --;
      return (HIT_MISS);
    }
  } /* end mounted combat check */

  /* You must have at least one hand free to use this feat.
   * Once per round when you would normally be hit with an attack from a ranged
   * weapon, you may deflect it so that you take no damage from it. You must be
   * aware of the attack and not flat-footed. Attempting to deflect a ranged
   * attack doesn't count as an action. Unusually massive ranged weapons (such
   * as boulders or ballista bolts) and ranged attacks generated by natural
   * attacks or spell effects can't be deflected. */
  if (attack_type == ATTACK_TYPE_RANGED && HAS_FEAT(victim, FEAT_DEFLECT_ARROWS) &&
      DEFLECT_ARROWS_LEFT(victim) > 0 && has_dex_bonus_to_ac(ch, victim) && HAS_FREE_HAND(victim))
  {
    if (HAS_FEAT(victim, FEAT_SNATCH_ARROWS))
    {
      act("\tnWith inhuman dexterity you quickly snatch out of the air $o\tn that was fired at "
          "you!",
          FALSE, victim, missile, ch, TO_CHAR);
      act("\tnWith inhuman dexterity $n snatches out of the air $o\tn that you fired!", FALSE,
          victim, missile, ch, TO_VICT | TO_SLEEP);
      act("\tnWith inhuman dexterity $n snatches out of the air $o that $N fired!", FALSE, victim,
          missile, ch, TO_NOTVICT);
    }
    else
    {
      act("\tnYou deftly deflect $o out of the air, fired by $N!", FALSE, victim, missile, ch,
          TO_CHAR);
      act("\tn$n deftly deflects $o out of the air, that you fired!", FALSE, victim, missile, ch,
          TO_VICT | TO_SLEEP);
      act("\tn$n deftly deflects $o out of the air, that was fired by $N!", FALSE, victim, missile,
          ch, TO_NOTVICT);
    }
    DEFLECT_ARROWS_LEFT(victim)
    --;
    return (HIT_MISS);
  }

  if (attack_type == ATTACK_TYPE_RANGED && AFF_FLAGGED(victim, AFF_WIND_WALL) && dice(1, 10) <= 3)
  {
    act("Your wall of wind throws aside $N's shot.", FALSE, victim, 0, ch, TO_CHAR);
    act("$n's wall of wind throws aside Your shot.", FALSE, victim, 0, ch, TO_VICT);
    act("$n's wall of wind throws aside $N's shot.", FALSE, victim, 0, ch, TO_NOTVICT);
    return (HIT_MISS);
  }

  if (attack_type == ATTACK_TYPE_RANGED && affected_by_spell(victim, SPELL_PROTECTION_FROM_ARROWS))
  {
    struct affected_type *afx = NULL;
    for (afx = victim->affected; afx; afx = afx->next)
    {
      if (afx->spell == SPELL_PROTECTION_FROM_ARROWS)
        break;
    }

    if (--afx->modifier <= 0)
      affect_from_char(victim, SPELL_PROTECTION_FROM_ARROWS);

    act("An invisible barrier forces $n's shot wide.", FALSE, ch, 0, victim, TO_ROOM);
    act("An invisible barrier forces your shot wide.", FALSE, ch, 0, victim, TO_CHAR);
    return (HIT_MISS);
  }

  if (can_hit <= 0)
  {
    /* So if we have actually hit, then dam > 0. This is how we process a miss. */
    handle_missed_attack(ch, victim, type, w_type, dam_type, attack_type, missile);
    if (current_shot && current_shot->extra_projectile)
      handle_missed_attack(ch, victim, type, w_type, dam_type, attack_type,
                           current_shot->extra_projectile);
  }
  else
  {
    /* Resolve the original target's avoidance before parry/interception. */
    ch->epic_attack_critical = is_critical;
    ch->epic_attack_dodged = FALSE;
    if (ch->epic_attack_depth == 1 &&
        attack_type != ATTACK_TYPE_PSIONICS && attack_type != ATTACK_TYPE_ELDRITCH_BLAST &&
        (weapon_defense || (type == TYPE_UNDEFINED &&
         (epic_feat_rank(victim, FEAT_EPIC_DODGE) || epic_feat_rank(ch, FEAT_EPIC_ANATOMICAL_SAVANT)))))
    {
      if (native_weapon_avoidance(ch, victim, w_type, dam_type, attack_type) < 0)
        return HIT_MISS;
      ch->epic_prechecked_victim = GET_ID(victim);
      if (epic_third_dodge(ch, victim, w_type, dam_type))
      {
        ch->epic_prechecked_victim = 0;
        ch->epic_attack_dodged = FALSE;
        return HIT_MISS;
      }
      if (weapon_defense)
      {
        if (class_measured_parry(ch, victim, calc_bab + modified_diceroll, is_critical, attack_type))
        {
          /* A counterattack may extract either participant. */
          return HIT_MISS;
        }
        struct char_data *guard = class_intercept(ch, victim);
        if (guard != victim)
        {
          victim = guard;
          if (is_critical && IS_IMMUNE_CRITS(ch, victim)) is_critical = FALSE;
        }
        ch->epic_prechecked_victim = GET_ID(victim);
      }
    }
    /* OK, attack should be a success at this stage */
    dam = handle_successful_attack(ch, victim, wielded, dam, w_type, type, diceroll, is_critical,
                                   attack_type, dam_type, missile, &technique, &epic_attack);
    ch->epic_prechecked_victim=0;
    if(ch->epic_attack_dodged) {ch->epic_attack_dodged=FALSE;return HIT_MISS;}

  }

  if (is_critical)
  {
    /* apply critical feats first */
    if (HAS_FEAT(ch, FEAT_STUNNING_CRITICAL))
      mag_affects(MAX(20, GET_LEVEL(ch)), ch, victim, NULL, ABILITY_STUNNING_CRITICAL, SAVING_FORT,
                  CAST_INNATE, 0);
    else if (HAS_FEAT(ch, FEAT_STAGGERING_CRITICAL))
      mag_affects(MAX(20, GET_LEVEL(ch)), ch, victim, NULL, ABILITY_STAGGERING_CRITICAL,
                  SAVING_FORT, CAST_INNATE, 0);
    if (HAS_FEAT(ch, FEAT_BLEEDING_CRITICAL))
      mag_affects(MAX(20, GET_LEVEL(ch)), ch, victim, NULL, ABILITY_BLEEDING_CRITICAL, SAVING_FORT,
                  CAST_INNATE, 0);
    if (HAS_FEAT(ch, FEAT_SICKENING_CRITICAL))
      mag_affects(MAX(20, GET_LEVEL(ch)), ch, victim, NULL, ABILITY_SICKENING_CRITICAL, SAVING_FORT,
                  CAST_INNATE, 0);
    if (HAS_FEAT(ch, FEAT_CENSORING_CRITICAL))
      mag_affects(MAX(20, GET_LEVEL(ch)), ch, victim, NULL, ABILITY_CENSORING_CRITICAL, SAVING_WILL,
                  CAST_INNATE, 0);

    /* Showstopper perk: apply -2 AC and -2 to-hit debuff on critical hit confirmation */
    if (has_bard_showstopper(ch))
    {
      mag_affects(MAX(20, GET_LEVEL(ch)), ch, victim, NULL, AFFECT_BARD_SHOWSTOPPER, SAVING_FORT,
                  CAST_INNATE, 0);
    }

    /* Crippling Blow - Berserker Primal Warrior perk */
    int crippling_chance = get_berserker_crippling_blow_chance(ch);
    if (crippling_chance > 0 && !IS_IMMUNE_CRITS(ch, victim))
    {
      /* Roll for chance to apply slow */
      if (rand_number(1, 100) <= crippling_chance)
      {
        /* Apply slow effect for 3 rounds - no save */
        struct affected_type af = {0};
        new_affect(&af);
        af.spell = PERK_BERSERKER_CRIPPLING_BLOW;
        af.duration = 3;
        SET_BIT_AR(af.bitvector, AFF_SLOW);
        affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
        act("\tR[\tDCRIPPLING BLOW\tR]\tn $n's devastating strike cripples your movement!", FALSE,
            ch, 0, victim, TO_VICT);
        act("\tR[\tDCRIPPLING BLOW\tR]\tn Your critical strike cripples $N's movement!", FALSE, ch,
            0, victim, TO_CHAR);
        act("\tR[\tDCRIPPLING BLOW\tR]\tn $n's critical strike cripples $N!", FALSE, ch, 0, victim,
            TO_NOTVICT);
      }
    }

    /* perform teamwork feats */
    if (is_flanked(ch, victim))
      teamwork_attacks_of_opportunity(victim, 0, FEAT_OUTFLANK);
    if (teamwork_using_shield(ch, FEAT_SEIZE_THE_MOMENT))
      teamwork_attacks_of_opportunity(victim, 0, FEAT_SEIZE_THE_MOMENT);
  }

  /* Stunning Blow - Berserker Primal Warrior perk (triggers on any successful hit after rage) */
  if (AFF_FLAGGED(ch, AFF_NEXTATTACK_STUN) && can_hit > 0)
  {
    /* Remove the flag */
    REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_NEXTATTACK_STUN);

    /* Target makes Fortitude save or is stunned for 2 rounds */
    int dc = 10 + GET_LEVEL(ch) + GET_STR_BONUS(ch);
    if (!savingthrow_flatdc(ch, victim, SAVING_FORT, 0, dc, CAST_INNATE, NOSCHOOL, 0))
    {
      struct affected_type af = {0};
      new_affect(&af);
      af.spell = PERK_BERSERKER_STUNNING_BLOW;
      af.duration = 2;
      SET_BIT_AR(af.bitvector, AFF_STUN);
      affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);

      act("\tY[\tRSTUNNING BLOW\tY]\tn $n's overwhelming attack \tYSTUNS\tn you!", FALSE, ch, 0,
          victim, TO_VICT);
      act("\tY[\tRSTUNNING BLOW\tY]\tn Your overwhelming attack \tYSTUNS\tn $N!", FALSE, ch, 0,
          victim, TO_CHAR);
      act("\tY[\tRSTUNNING BLOW\tY]\tn $n's overwhelming attack \tYSTUNS\tn $N!", FALSE, ch, 0,
          victim, TO_NOTVICT);
    }
    else
    {
      act("$N resists your stunning blow!", FALSE, ch, 0, victim, TO_CHAR);
    }
  }

  /* Frostbite Refrain I: Apply -1 to attack debuff on natural 20 while performing */
  if (!IS_NPC(ch) && diceroll == 20 && has_bard_frostbite_refrain(ch) && can_hit > 0)
  {
    int debuff_modifier = get_bard_frostbite_natural_20_debuff(ch);
    if (debuff_modifier < 0)
    {
      struct affected_type af = {0};
      new_affect(&af);
      af.spell = PERK_BARD_FROSTBITE_REFRAIN_I;
      af.location = APPLY_HITROLL;
      af.duration = 1;               /* 1 round */
      af.modifier = debuff_modifier; /* -1 to attack */
      af.bonus_type = BONUS_TYPE_UNDEFINED;
      affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);

      act("\tC[\tBFROSTBITE\tC]\tn Your frostbite refrain freezes $N's movements, making them "
          "sluggish!",
          FALSE, ch, 0, victim, TO_CHAR);
      act("\tC[\tBFROSTBITE\tC]\tn The bitter cold from $n's refrain freezes your movements, "
          "making them sluggish!",
          FALSE, ch, 0, victim, TO_VICT);
      act("\tC[\tBFROSTBITE\tC]\tn $n's frostbite refrain freezes $N!", FALSE, ch, 0, victim,
          TO_NOTVICT);
    }
  }

  /* Frostbite Refrain II: Apply enhanced -2 to attack AND -1 to AC debuff on natural 20 while performing */
  if (!IS_NPC(ch) && diceroll == 20 && has_bard_frostbite_refrain_ii(ch) && can_hit > 0)
  {
    int attack_debuff = get_bard_frostbite_refrain_ii_natural_20_debuff_attack(ch);
    int ac_debuff = get_bard_frostbite_refrain_ii_natural_20_debuff_ac(ch);

    if (attack_debuff < 0)
    {
      struct affected_type af = {0};
      new_affect(&af);
      af.spell = PERK_BARD_FROSTBITE_REFRAIN_II;
      af.location = APPLY_HITROLL;
      af.duration = 1;             /* 1 round */
      af.modifier = attack_debuff; /* -2 to attack */
      af.bonus_type = BONUS_TYPE_UNDEFINED;
      affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
    }

    if (ac_debuff < 0)
    {
      struct affected_type af = {0};
      new_affect(&af);
      af.spell = PERK_BARD_FROSTBITE_REFRAIN_II;
      af.location = APPLY_AC;
      af.duration = 1;         /* 1 round */
      af.modifier = ac_debuff; /* -1 to AC */
      af.bonus_type = BONUS_TYPE_UNDEFINED;
      affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);
    }

    act("\tC[\tBFROSTBITE\tC]\tn Your enhanced frostbite refrain DEEPLY freezes $N, sapping their "
        "combat effectiveness!",
        FALSE, ch, 0, victim, TO_CHAR);
    act("\tC[\tBFROSTBITE\tC]\tn The bitter cold from $n's refrain DEEPLY freezes you, numbing "
        "your defenses!",
        FALSE, ch, 0, victim, TO_VICT);
    act("\tC[\tBFROSTBITE\tC]\tn $n's enhanced frostbite refrain DEEPLY freezes $N!", FALSE, ch, 0,
        victim, TO_NOTVICT);
  }

  /* Bard Warchanter: Commanding Cadence - Daze on melee hit (once per target per 5 rounds) */
  if (!IS_NPC(ch) && has_bard_commanding_cadence(ch) && can_hit > 0 &&
      !affected_by_spell(victim, PERK_BARD_COMMANDING_CADENCE))
  {
    int save_dc = 10 + (GET_CHA_BONUS(ch) / 2);

    if (!savingthrow(victim, ch, SAVING_WILL, save_dc, CAST_INNATE, GET_LEVEL(ch), ENCHANTMENT))
    {
      struct affected_type af = {0};
      new_affect(&af);
      af.spell = PERK_BARD_COMMANDING_CADENCE;
      af.location = APPLY_NONE;
      af.duration = 1; /* 1 round daze */
      SET_BIT_AR(af.bitvector, AFF_DAZED);
      af.bonus_type = BONUS_TYPE_UNDEFINED;
      affect_join(victim, &af, TRUE, FALSE, FALSE, FALSE);

      act("\tM[\tYCOMMANDING CADENCE\tM]\tn Your rhythm dazzles $N, leaving them dazed!", FALSE, ch,
          0, victim, TO_CHAR);
      act("\tM[\tYCOMMANDING CADENCE\tM]\tn The bard's commanding rhythm dazzles you, leaving you "
          "dazed!",
          FALSE, ch, 0, victim, TO_VICT);
      act("\tM[\tYCOMMANDING CADENCE\tM]\tn $n's commanding rhythm dazzles $N!", FALSE, ch, 0,
          victim, TO_NOTVICT);
    }

    /* Apply 5-round cooldown on this target */
    struct affected_type af = {0};
    new_affect(&af);
    af.spell = PERK_BARD_COMMANDING_CADENCE;
    af.location = APPLY_NONE;
    af.duration = 5; /* 5 round cooldown */
    af.bonus_type = BONUS_TYPE_UNDEFINED;
    affect_join(victim, &af, FALSE, FALSE, FALSE, FALSE);
  }

  /* Bard Warchanter: Winter's War March - Room-wide damage and slow (capstone) */
  if (!IS_NPC(ch) && has_bard_winters_war_march(ch) && can_hit > 0 &&
      !affected_by_spell(victim, PERK_BARD_WINTERS_WAR_MARCH))
  {
    int cold_damage = 0, i = 0;
    int num_dice = get_bard_winters_war_march_damage(ch);
    int save_dc = 10 + (GET_CHA_BONUS(ch) / 2);

    /* Roll 4d6 cold damage */
    for (i = 0; i < num_dice; i++)
      cold_damage += rand_number(1, 6);

    /* Check if victim saves */
    if (savingthrow(victim, ch, SAVING_WILL, save_dc, CAST_INNATE, GET_LEVEL(ch), EVOCATION))
    {
      cold_damage /= 2; /* Half damage on save */
      if (GET_HIT(victim) > 0 && cold_damage >= GET_HIT(victim) &&
          combat_death_knight_survive_execution(ch, victim, DAM_COLD))
        return HIT_MISS;

      /* Apply 1 round slow on successful save */
      struct affected_type af = {0};
      new_affect(&af);
      af.spell = PERK_BARD_WINTERS_WAR_MARCH;
      af.location = APPLY_STR;
      af.modifier = -4;
      af.duration = 1; /* 1 round */
      af.bonus_type = BONUS_TYPE_UNDEFINED;
      affect_join(victim, &af, FALSE, FALSE, FALSE, FALSE);

      act("\tC[\tBWINTER'S WAR MARCH\tC]\tn You partially resist the frigid martial anthem, taking "
          "\tW%d\tn cold damage and moving slowly!",
          FALSE, ch, 0, victim, TO_VICT);
      GET_HIT(victim) -= cold_damage;
    }
    else
    {
      if (GET_HIT(victim) > 0 && cold_damage >= GET_HIT(victim) &&
          combat_death_knight_survive_execution(ch, victim, DAM_COLD))
        return HIT_MISS;
      /* Full damage + 3 round slow on failed save */
      struct affected_type af = {0};
      new_affect(&af);
      af.spell = PERK_BARD_WINTERS_WAR_MARCH;
      af.location = APPLY_STR;
      af.modifier = -4;
      af.duration = 3; /* 3 rounds */
      af.bonus_type = BONUS_TYPE_UNDEFINED;
      affect_join(victim, &af, FALSE, FALSE, FALSE, FALSE);

      act("\tC[\tBWINTER'S WAR MARCH\tC]\tn The devastating martial anthem freezes you, dealing "
          "\tW%d\tn cold damage and severely slowing your movement!",
          FALSE, ch, 0, victim, TO_VICT);
      GET_HIT(victim) -= cold_damage;
    }

    act("\tC[\tBWINTER'S WAR MARCH\tC]\tn Your martial anthem engulfs $N in frigid power!", FALSE,
        ch, 0, victim, TO_CHAR);
    act("\tC[\tBWINTER'S WAR MARCH\tC]\tn $n's martial anthem engulfs $N in frigid power!", FALSE,
        ch, 0, victim, TO_NOTVICT);

    /* Apply cooldown so this doesn't proc constantly */
    struct affected_type af_cd = {0};
    new_affect(&af_cd);
    af_cd.spell = PERK_BARD_WINTERS_WAR_MARCH;
    af_cd.location = APPLY_NONE;
    af_cd.duration = 2; /* 2 round cooldown between procs */
    af_cd.bonus_type = BONUS_TYPE_UNDEFINED;
    affect_join(victim, &af_cd, FALSE, FALSE, FALSE, FALSE);
  }

  hitprcnt_mtrigger(victim); // hitprcnt trigger

  // This goes last because we're extracting ch in certain conditions within
  if (victim && affected_by_spell(victim, SPELL_BANISHING_BLADE))
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED))
    {
    }
    else
    {
      if (!ch->char_specials.banishing_blade_procced_this_round)
      {
        ch->char_specials.banishing_blade_procced_this_round = TRUE;

        if (!affected_by_spell(ch, AFFECT_IMMUNITY_BANISHING_BLADE))
        {
          if (perform_knockdown(victim, ch, SPELL_BANISHING_BLADE, true, true))
          {
            if (IS_NPC(ch) && isSummonMob(GET_MOB_VNUM(ch)) && GET_LEVEL(victim) >= GET_LEVEL(ch))
            {
              if (!mag_resistance(victim, ch, 0) &&
                  !savingthrow(victim, ch, SAVING_WILL, 0, CAST_WEAPON_SPELL, CASTER_LEVEL(victim),
                               ABJURATION))
              {
                act("Your banishing blade has dismissed $N back to their place of origin.", FALSE,
                    victim, 0, ch, TO_CHAR);
                act("$n's banishing blade has dismissed You back to your place of origin.", FALSE,
                    victim, 0, ch, TO_VICT);
                act("$n's banishing blade has dismissed $N back to their place of origin.", FALSE,
                    victim, 0, ch, TO_NOTVICT);
                extract_char(ch);
              }
              else
              {
                // They're staggered for a round on a successful save
                new_affect(&af);
                af.spell = STATUS_AFFECT_STAGGERED;
                af.location = APPLY_SPECIAL;
                af.duration = 1;
                af.modifier = 1;
                SET_BIT_AR(af.bitvector, AFF_STAGGERED);
                affect_to_char(ch, &af);
              }
            }

            // on a successful trip attempt, they will be immune to the effect for 4 rounds.
            // we check for (ch) here in case they were extracted above.
            if (ch)
            {
              new_affect(&af);
              af.spell = AFFECT_IMMUNITY_BANISHING_BLADE;
              af.location = APPLY_SPECIAL;
              af.duration = 4;
              af.modifier = 1;
              affect_to_char(ch, &af);
            }
          }
        }
      }
    }
  }

  /* Overwhelming Force - power attack stagger chance */
  if (!IS_NPC(ch) && has_berserker_overwhelming_force(ch) && AFF_FLAGGED(ch, AFF_POWER_ATTACK) &&
      dam > 0 && victim && !DEAD(victim))
  {
    if (dice(1, 100) <= 15) /* 15% chance */
    {
      struct affected_type af;
      new_affect(&af);
      af.spell = STATUS_AFFECT_STAGGERED;
      af.location = APPLY_SPECIAL;
      af.duration = 2;
      af.modifier = 1;
      SET_BIT_AR(af.bitvector, AFF_STAGGERED);
      affect_to_char(victim, &af);

      act("\tRYour overwhelming power attack staggers $N!\tn", FALSE, ch, 0, victim, TO_CHAR);
      act("\tR$n's overwhelming power attack staggers YOU!\tn", FALSE, ch, 0, victim, TO_VICT);
      act("\tR$n's overwhelming power attack staggers $N!\tn", FALSE, ch, 0, victim, TO_NOTVICT);
    }
  }

  if (!IS_NPC(ch) && has_berserker_relentless_assault(ch) &&
      affected_by_spell(ch, AFFECT_BERSERKER_BLOOD_FRENZY) && AFF_FLAGGED(ch, AFF_POWER_ATTACK) &&
      dam > 0 && victim && !DEAD(victim))
  {
    struct affected_type *af = NULL;
    int current_penalty = 0;

    for (af = victim->affected; af; af = af->next)
    {
      if (af->spell == AFFECT_BERSERKER_RELENTLESS_ASSAULT && af->location == APPLY_AC_NEW &&
          af->modifier < 0)
      {
        current_penalty += -af->modifier;
      }
    }

    if (current_penalty < 5)
    {
      struct affected_type debuff;

      new_affect(&debuff);
      debuff.spell = AFFECT_BERSERKER_RELENTLESS_ASSAULT;
      debuff.duration = 3;
      debuff.location = APPLY_AC_NEW;
      debuff.modifier = -1;
      debuff.bonus_type = BONUS_TYPE_UNDEFINED;
      affect_to_char(victim, &debuff);

      act("\tRYour relentless assault tears away $N's defenses!\tn", FALSE, ch, 0, victim, TO_CHAR);
      act("\tR$n's relentless assault tears away your defenses!\tn", FALSE, ch, 0, victim, TO_VICT);
      act("\tR$n's relentless assault tears away $N's defenses!\tn", FALSE, ch, 0, victim,
          TO_NOTVICT);
    }
  }

  return dam;
}

/* ch dual wielding or is trelux */
int is_dual_wielding(struct char_data *ch)
{
  if (IS_WILDSHAPED(ch) || IS_MORPHED(ch))
    return FALSE;

#if !defined(CAMPAIGN_DL) && !defined(CAMPAIGN_FR)
  if (GET_EQ(ch, WEAR_WIELD_OFFHAND) || GET_RACE(ch) == RACE_TRELUX)
#else
  if (GET_EQ(ch, WEAR_WIELD_OFFHAND))
#endif
    return TRUE;

  if (is_using_double_weapon(ch))
    return TRUE;

  return FALSE;
}

#define MODE_2_WPN 1       /* two weapon fighting equivalent (reduce two weapon fighting penalty) */
#define MODE_IMP_2_WPN 2   /* improved two weapon fighting - extra attack at -5 */
#define MODE_GREAT_2_WPN 3 /* greater two weapon fighting - extra attack at -10 */
#define MODE_EPIC_2_WPN 4  /* perfect two weapon fighting - extra attack */
int is_skilled_dualer(struct char_data *ch, int mode)
{
  switch (mode)
  {
  case MODE_2_WPN:
    if (IS_NPC(ch))
      return TRUE;
    else if (!IS_NPC(ch) && (HAS_FEAT(ch, FEAT_TWO_WEAPON_FIGHTING) ||
                             (compute_gear_armor_type(ch) <= ARMOR_TYPE_LIGHT &&
                              HAS_FEAT(ch, FEAT_DUAL_WEAPON_FIGHTING))))
    {
      return TRUE;
    }
    else
      return FALSE;
  case MODE_IMP_2_WPN:
    if (IS_NPC(ch) && (GET_CLASS(ch) == CLASS_RANGER || GET_CLASS(ch) == CLASS_ROGUE))
      return TRUE;
    else if (!IS_NPC(ch) && (HAS_FEAT(ch, FEAT_IMPROVED_TWO_WEAPON_FIGHTING) ||
                             (compute_gear_armor_type(ch) <= ARMOR_TYPE_LIGHT &&
                              HAS_FEAT(ch, FEAT_IMPROVED_DUAL_WEAPON_FIGHTING))))
    {
      return TRUE;
    }
    else
      return FALSE;
  case MODE_GREAT_2_WPN:
    if (IS_NPC(ch) && GET_LEVEL(ch) >= 17 &&
        (GET_CLASS(ch) == CLASS_RANGER || GET_CLASS(ch) == CLASS_ROGUE))
      return TRUE;
    else if (!IS_NPC(ch) && (HAS_FEAT(ch, FEAT_GREATER_TWO_WEAPON_FIGHTING) ||
                             (compute_gear_armor_type(ch) <= ARMOR_TYPE_LIGHT &&
                              HAS_FEAT(ch, FEAT_GREATER_DUAL_WEAPON_FIGHTING))))
    {
      return TRUE;
    }
    else
      return FALSE;
  case MODE_EPIC_2_WPN:
    if (IS_NPC(ch) && GET_LEVEL(ch) >= 24 &&
        (GET_CLASS(ch) == CLASS_RANGER || GET_CLASS(ch) == CLASS_ROGUE))
      return TRUE;
    else if (!IS_NPC(ch) && (HAS_FEAT(ch, FEAT_PERFECT_TWO_WEAPON_FIGHTING) ||
                             (compute_gear_armor_type(ch) <= ARMOR_TYPE_LIGHT &&
                              HAS_FEAT(ch, FEAT_PERFECT_DUAL_WEAPON_FIGHTING))))
    {
      return TRUE;
    }
    else
      return FALSE;
  }

  log("ERR: is_skilled_dualer() reached end!");

  return 0;
}

/* common dummy check in perform_attacks()
   expanded this for dummy checking outside of perform_attacks via 'strict' mode -zusuk */
int valid_fight_cond(struct char_data *ch, bool strict)
{
  if (!ch)
    return FALSE;

  if (FIGHTING(ch) && !strict)
  {
    /* Don't update position if target is already dead - prevents changing POS_DEAD to POS_RESTING */
    if (GET_POS(FIGHTING(ch)) != POS_DEAD)
      update_pos(FIGHTING(ch));
    if (GET_POS(FIGHTING(ch)) != POS_DEAD && IN_ROOM(FIGHTING(ch)) == IN_ROOM(ch))

      return TRUE;
  }
  else if (strict && FIGHTING(ch))
  {
    /* Don't update position if target is already dead - prevents changing POS_DEAD to POS_RESTING */
    if (GET_POS(FIGHTING(ch)) != POS_DEAD)
      update_pos(FIGHTING(ch));
    update_pos(ch);
    if (GET_POS(FIGHTING(ch)) != POS_DEAD && IN_ROOM(ch) != NOWHERE && GET_POS(ch) > POS_SLEEPING &&
        IN_ROOM(FIGHTING(ch)) == IN_ROOM(ch) && GET_HIT(FIGHTING(ch)) >= 1 && GET_HIT(ch) >= 1)

      return TRUE;
  }

  return FALSE;
}

/* returns # of attacks and has mode functionality */
#define ATTACK_CAP 3                       /* MAX # of main-hand BONUS attacks */
#define MONK_CAP (ATTACK_CAP + 2)          /* monks main-hand bonus attack cap */
#define NPC_ATTACK_CAP (MONK_CAPK_CAP + 2) /* high level NPC bonus attack cap */
#define TWO_WPN_PNLTY -5                   /* improved two weapon fighting */
#define GREAT_TWO_PNLY -10                 /* greater two weapon fighting */
#define EPIC_TWO_PNLTY 0                   /* perfect two weapon fighting */
/* mode functionality */
#define NORMAL_ATTACK_ROUTINE 0     /*mode = 0  normal attack routine*/
#define RETURN_NUM_ATTACKS 1        /*mode = 1  return # of attacks, nothing else*/
#define DISPLAY_ROUTINE_POTENTIAL 2 /*mode = 2  display attack routine potential*/
/* Phase determines what part of the combat round we are currently
 * in.  Each combat round is broken up into 3 2-second phases.
 * Attacks are split among the phases (for a full-round-action)
 * in the following pattern:
 * For 1 attack:
 *   Phase 1 - Attack once.
 *   Phase 2 - Do Nothing.
 *   Phase 3 - Do Nothing.
 * For 2 attacks:
 *   Phase 1 - Attack once.
 *   Phase 2 - Attack once.
 *   Phase 3 - Do Nothing.
 * For 4 attacks:
 *   Phase 1 - Attack twice.
 *   Phase 2 - Attack once.
 *   Phase 3 - Attack once.  ...ETC... */
#define PHASE_0 0
#define PHASE_1 1
#define PHASE_2 2
#define PHASE_3 3
static bool monster_uses_natural_routine(struct char_data *ch)
{
  return IS_NPC(ch) && (ch->monster_natural.bite || ch->monster_natural.claw || ch->monster_natural.gore) &&
         !GET_EQ(ch,WEAR_WIELD_1) && !GET_EQ(ch,WEAR_WIELD_2H) && !GET_EQ(ch,WEAR_WIELD_OFFHAND);
}

static int monster_natural_routine(struct char_data *ch, int mode, int phase, bool single)
{
  int i, n=0, count=ch->monster_natural.bite+ch->monster_natural.claw+ch->monster_natural.gore;
  int types[3]={ATTACK_TYPE_PRIMARY_EVO_BITE,ATTACK_TYPE_PRIMARY_EVO_CLAWS,ATTACK_TYPE_PRIMARY_EVO_GORE};
  int counts[3]={ch->monster_natural.bite,ch->monster_natural.claw,ch->monster_natural.gore};
  long id=GET_ID(ch);
  int kind, k;
  if (single) count=1;
  if (mode==RETURN_NUM_ATTACKS) return count;
  for (kind=0; kind<3; kind++)
    for (k=0; k<counts[kind] && n<count; k++,n++)
    {
      if (mode==NORMAL_ATTACK_ROUTINE && phase!=PHASE_0 && phase!=1+(n%3)) continue;
      if (mode==NORMAL_ATTACK_ROUTINE && valid_fight_cond(ch,FALSE))
        GET_ATTACKS_THIS_ROUND(ch)++;
      i=perform_natural_attack(ch,mode,PHASE_0,types[kind],count,FALSE);
      if (mode==NORMAL_ATTACK_ROUTINE && (i<0 || find_char(id)!=ch)) return count;
    }
  return count;
}

void monster_charge_attacks(struct char_data *ch, struct char_data *victim)
{
  long attacker_id=GET_ID(ch);
  if (!FIGHTING(ch)) set_fighting(ch,victim);
  if (!FIGHTING(victim)) set_fighting(victim,ch);
  ch->char_specials.monster_charge_pending=TRUE;
  if (ch->monster_pounce)
  {
    perform_attacks(ch,NORMAL_ATTACK_ROUTINE,PHASE_0);
    if (find_char(attacker_id)==ch && FIGHTING(ch)==victim) monster_rake_attacks(ch,TRUE);
  }
  else if (monster_uses_natural_routine(ch))
    monster_natural_routine(ch,NORMAL_ATTACK_ROUTINE,PHASE_0,TRUE);
  else
    hit(ch,victim,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);
  if (find_char(attacker_id)==ch)
  {
    ch->char_specials.monster_charge_pending=FALSE;
    if (affected_by_spell(ch,SKILL_CHARGE)) affect_from_char(ch,SKILL_CHARGE);
  }
}

static int perform_staggered_attack(struct char_data *ch, int mode, int phase)
{
  int penalty = 0;
  int wpn_reload_status = 0;
  struct obj_data *wielded = NULL;

  if (mode == RETURN_NUM_ATTACKS)
    return 1;

  if (mode == DISPLAY_ROUTINE_POTENTIAL)
  {
    send_to_char(ch, "Staggered: limited to one attack per round.\r\n");

    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTOBLAST) && HAS_FEAT(ch, FEAT_ELDRITCH_BLAST) &&
        GET_ELDRITCH_SHAPE(ch) != WARLOCK_HIDEOUS_BLOW)
    {
      if (RIDING(ch) && !HAS_FEAT(ch, FEAT_MOUNTED_ARCHERY))
        penalty -= 4;

      send_to_char(ch, "Eldritch Blast, Attack Bonus: %d; Damage: %dd6\r\n",
                   compute_attack_bonus(ch, ch, ATTACK_TYPE_RANGED) + penalty,
                   HAS_FEAT(ch, FEAT_ELDRITCH_BLAST) + HAS_FEAT(ch, FEAT_EPIC_ELDRITCH_BLAST));
    }
    else if (is_using_ranged_weapon(ch, TRUE))
    {
      send_to_char(ch, "Ranged Attack Bonus:  %d; ",
                   compute_attack_bonus(ch, ch, ATTACK_TYPE_RANGED));
      compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_RANGED, FALSE,
                         ATTACK_TYPE_RANGED, 0);
    }
    else
    {
      send_to_char(ch, "Mainhand, Attack Bonus:  %d; ",
                   compute_attack_bonus(ch, ch, ATTACK_TYPE_PRIMARY));
      compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_PRIMARY, FALSE,
                         ATTACK_TYPE_PRIMARY, 0);
    }

    return 1;
  }

  if (mode != NORMAL_ATTACK_ROUTINE)
    return 0;

  if (phase != PHASE_0 && phase != PHASE_1)
    return 0;

  if (GET_ATTACKS_THIS_ROUND(ch) >= 1 || !FIGHTING(ch) || !valid_fight_cond(ch, FALSE))
    return 0;

  if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTOBLAST) && HAS_FEAT(ch, FEAT_ELDRITCH_BLAST) &&
      GET_ELDRITCH_SHAPE(ch) != WARLOCK_HIDEOUS_BLOW)
  {
    GET_ATTACKS_THIS_ROUND(ch)++;
    call_magic(ch, FIGHTING(ch), NULL, WARLOCK_ELDRITCH_BLAST, 0, GET_WARLOCK_LEVEL(ch),
               CAST_INNATE);
    return 0;
  }

  if (can_fire_ammo(ch, TRUE) && FIRING(ch))
  {
    if (RIDING(ch) && !IS_NPC(ch) && !HAS_FEAT(ch, FEAT_MOUNTED_ARCHERY))
      penalty -= 4;

    wpn_reload_status =
        hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, penalty, ATTACK_TYPE_RANGED);

    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTORELOAD))
      auto_reload_weapon(ch, TRUE);

    if (wpn_reload_status != HIT_NEED_RELOAD && !can_fire_ammo(ch, FALSE))
    {
      if (!THROWING(ch) && !ranged_weapon_melee_type(ch, get_wielded(ch, ATTACK_TYPE_PRIMARY)))
        stop_fighting(ch);
      FIRING(ch) = FALSE;
    }

    return 0;
  }

  wielded = is_using_ranged_weapon(ch, TRUE);
  if (wielded && !ranged_weapon_melee_type(ch, wielded))
  {
    send_to_char(ch, "You can not use a ranged weapon in melee combat: ");
    can_fire_ammo(ch, FALSE);

    if (is_reloading_weapon(ch, wielded, TRUE) && !weapon_is_loaded(ch, wielded, FALSE) &&
        !IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTORELOAD))
      auto_reload_weapon(ch, TRUE);

    return 0;
  }

  if (monster_uses_natural_routine(ch))
  {
    monster_natural_routine(ch,mode,phase,TRUE);
  }
  else hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, ATTACK_TYPE_PRIMARY);
  return 0;
}

/* Keep ranged attack type (DEX, ammunition, effects), selecting the actual
 * offhand launcher only for the duration of its attack/display/reload. */
static int hand_crossbow_offhand_attacks(struct char_data *ch, int mode, int phase, int penalty)
{
  int i, count = 1;
  bool previous;
  if (!dual_hand_crossbows(ch)) return 0;
  if (!IS_NPC(ch))
  {
    if (is_skilled_dualer(ch, MODE_IMP_2_WPN)) count++;
    if (is_skilled_dualer(ch, MODE_GREAT_2_WPN)) count++;
    if (is_skilled_dualer(ch, MODE_EPIC_2_WPN)) count++;
  }
  previous = ch->char_specials.ranged_offhand;
  ch->char_specials.ranged_offhand = TRUE;
  for (i = 0; i < count; i++)
  {
    int iterative = i == 3 ? 0 : -5 * i;
    if (mode == DISPLAY_ROUTINE_POTENTIAL)
    {
      send_to_char(ch, "Offhand Ranged Attack Bonus:  %d; ",
                   compute_attack_bonus(ch, ch, ATTACK_TYPE_RANGED) + penalty + iterative);
      compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_RANGED,
                         FALSE, ATTACK_TYPE_RANGED, 0);
    }
    else if (mode == NORMAL_ATTACK_ROUTINE &&
             (phase == PHASE_0 || phase == (i + 1) % 3 + 1) && FIGHTING(ch))
    {
      int result;
      if (!dual_hand_crossbows(ch) || !can_fire_ammo(ch, TRUE)) break;
      ch->char_specials.manyshot_pending = FALSE;
      result = hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC,
                   penalty + iterative, ATTACK_TYPE_RANGED);
      if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTORELOAD)) auto_reload_weapon(ch, TRUE);
      if (result == HIT_NEED_RELOAD || !FIGHTING(ch)) break;
    }
  }
  ch->char_specials.ranged_offhand = previous;
  return count;
}

/* A repeater can accelerate one full attack per round, never chain procs.
 * Called only after an ordinary ranged attack; displays and single standard
 * attacks never roll. The extra shot still needs a loaded weapon and ammo. */
static void try_repeater_bonus_attack(struct char_data *ch, int penalty)
{
  struct obj_data *weapon = is_using_ranged_weapon(ch, TRUE);
  if (ch->char_specials.repeater_bonus_checked || !weapon ||
      GET_OBJ_TYPE(weapon) != ITEM_WEAPON ||
      (GET_WEAPON_TYPE(weapon) != WEAPON_TYPE_LIGHT_REP_XBOW &&
       GET_WEAPON_TYPE(weapon) != WEAPON_TYPE_HEAVY_REP_XBOW) ||
      !is_proficient_with_weapon(ch, GET_WEAPON_TYPE(weapon)) ||
      !FIGHTING(ch) || !valid_fight_cond(ch, FALSE) || AFF_FLAGGED(ch, AFF_STAGGERED))
    return;

  ch->char_specials.repeater_bonus_checked = TRUE;
  if (GET_OBJ_VAL(weapon, 5) <= 0 || !can_fire_ammo(ch, TRUE) ||
      !combat_attack_in_range(ch, FIGHTING(ch), ATTACK_TYPE_RANGED, weapon) ||
      rand_number(1, 100) > 10)
    return;

  send_to_char(ch, "Your repeater's mechanism lets you snap off an extra shot!\r\n");
  ch->char_specials.manyshot_pending = FALSE;
  hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, penalty, ATTACK_TYPE_RANGED);
  if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTORELOAD))
    auto_reload_weapon(ch, TRUE);
}

int perform_attacks(struct char_data *ch, int mode, int phase)
{
  int i = 0, penalty = 0, numAttacks = 0, bonus_mainhand_attacks = 0;
  int attacks_at_max_bab = 0;
  int ranged_attacks = 1; /* ranged combat gets 1 bonus attacks currently */
  bool dual = FALSE;
  bool perform_attack = FALSE;
  bool dragon_disciple_natural_routine = FALSE;
  /* so if ranged is not performed and we fall through to melee, we need to make
   * sure our attacks with max. BAB are maintained */
  int drop_an_attack_at_max_bab = 0;
  struct obj_data *wielded = NULL;
  int wpn_reload_status = 0;

  /* Check position..  we don't check < POS_STUNNED anymore */
  if (GET_POS(ch) == POS_DEAD || AFF_FLAGGED(ch,AFF_PETRIFIED))
    return (0);

  if (mode == NORMAL_ATTACK_ROUTINE && THROWING(ch) && FIGHTING(ch))
  {
    wielded = get_wielded(ch, ATTACK_TYPE_PRIMARY);
    if (combat_distance(ch, FIGHTING(ch)) <= combat_melee_range(ch, wielded) &&
        (!ch->char_specials.throw_opening_round || !get_throwing_source(ch)))
    {
      THROWING(ch) = FALSE;
      FIRING(ch) = FALSE;
    }
    else
    {
      FIRING(ch) = can_fire_ammo(ch, TRUE);
      if (!FIRING(ch))
        return 0;
    }
  }

  /* A standard action permits one attack. A full attack also needs the move
   * action, including any bonus attacks assigned to the first phase. */
  if ((mode == NORMAL_ATTACK_ROUTINE) && !is_action_available(ch, atSTANDARD, FALSE))
    return (0);

  /* Ammo exhaustion changes a bow to its melee fallback. Re-evaluate on every
   * real attack phase so refilling the pouch restores ranged combat, including
   * the single-attack path when no move action is available. */
  if (mode == NORMAL_ATTACK_ROUTINE && !IS_NPC(ch) && !THROWING(ch) &&
      is_using_ranged_weapon(ch, TRUE) && !is_throwing_weapon(ch, is_using_ranged_weapon(ch, TRUE)))
    FIRING(ch) = can_fire_ammo(ch, TRUE);

  /* Preserve the hoopak's explicit hybrid mode, including switching to melee. */
  wielded = get_wielded(ch, ATTACK_TYPE_PRIMARY);
  if (mode == NORMAL_ATTACK_ROUTINE && wielded && GET_OBJ_TYPE(wielded) == ITEM_WEAPON &&
      GET_OBJ_VAL(wielded, 0) == WEAPON_TYPE_HOOPAK)
    FIRING(ch) = can_fire_ammo(ch, TRUE);

  guard_check(ch, FIGHTING(ch)); /* this is the guard skill check */

  if (AFF_FLAGGED(ch, AFF_STAGGERED) ||
      (mode != DISPLAY_ROUTINE_POTENTIAL && !is_action_available(ch, atMOVE, FALSE)))
    return perform_staggered_attack(ch, mode, phase);

  /** BEGIN PROCESS OF COUNTING ATTACKS AND PENALTIES FOR SUCCESSIVE ATTACKS  **/

  /* level based bonus attacks, which is BAB / 5 up to the ATTACK_CAP
   * [note might need to add armor restrictions here?] */
  bonus_mainhand_attacks = MIN((NUM_ATTACKS_BAB(ch) - 1) / 5, ATTACK_CAP);

  /* monk flurry of blows */
  if (MONK_TYPE(ch) && monk_flurry_gear_ok(ch) && AFF_FLAGGED(ch, AFF_FLURRY_OF_BLOWS))
  {
    bonus_mainhand_attacks++;
    attacks_at_max_bab++;
    if (MONK_TYPE(ch) < 5)
      penalty = -2; /* flurry penalty */
    else if (MONK_TYPE(ch) < 9)
      penalty = -1; /* 9th level+, no more penalty to flurry! */
    if (penalty > 0 && has_perk(ch, PERK_MONK_FLURRY_FOCUS))
      penalty -= 1;
    if (mode != 2 && check_monk_extra_flurry_attack(ch))
    {
      bonus_mainhand_attacks++;
      attacks_at_max_bab++;
    }
    if (HAS_FEAT(ch, FEAT_GREATER_FLURRY))
    { /* FEAT_GREATER_FLURRY, 11th level */
      bonus_mainhand_attacks++;
      attacks_at_max_bab++;
      if (MONK_TYPE(ch) >= 15)
      {
        bonus_mainhand_attacks++;
        attacks_at_max_bab++;
      }
    }
  }

  /* high level NPCs get bonus attacks at max-bab! */
  if (IS_NPC(ch) && GET_LEVEL(ch) > 30)
  {
    bonus_mainhand_attacks += GET_LEVEL(ch) - 30;
    attacks_at_max_bab += GET_LEVEL(ch) - 30;
  }

  /* raging critical bonus attack */
  if (affected_by_spell(ch, SKILL_RAGE) && HAS_FEAT(ch, FEAT_DEATHLESS_FRENZY))
  {
    bonus_mainhand_attacks++;
    attacks_at_max_bab++;
  }

  /* Elemental Embodiment (Air) - 10% chance for an extra attack */
  if (mode != 2 && !IS_NPC(ch) && GET_ELEMENTAL_EMBODIMENT_TIMER(ch) > 0 &&
      GET_ELEMENTAL_EMBODIMENT_TYPE(ch) == 3)
  {
    if (rand_number(1, 100) <= 10)
    {
      bonus_mainhand_attacks++;
      attacks_at_max_bab++;
      send_to_char(ch, "\tW[\tCAir Embodiment grants you an extra attack!\tW]\tn\r\n");
    }
  }

  /* An awakened dancing weapon makes one extra attack in a full routine. */
  if (clan_enchant_wielded(ch, WEAPON_SPECAB_DANCING)) {
    bonus_mainhand_attacks++;
    attacks_at_max_bab++;
  }

  /* Haste or equivalent gives one extra attack, ranged or melee, at max BAB. */
  if (AFF_FLAGGED(ch, AFF_HASTE) || final_batch_fervor(ch, FERVOR_ATTACK) || (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_BLINDING_SPEED)) ||
      (has_speed_weapon(ch)))
  {
    ranged_attacks++;
    attacks_at_max_bab++;
  }

  /* Primal Avatar druid perk gives one extra attack while wild shaped */
  if (!IS_NPC(ch) && IS_WILDSHAPED(ch) && has_druid_primal_avatar(ch))
  {
    bonus_mainhand_attacks++;
    attacks_at_max_bab++;
  }

  if (mode == NORMAL_ATTACK_ROUTINE && phase == PHASE_1 && !AFF_FLAGGED(ch, AFF_STAGGERED) &&
      !IS_NPC(ch) && has_bard_supreme_style(ch) && is_affected_by_supreme_style(ch) &&
      !char_has_mud_event(ch, eSUPREME_STYLE_ATTACK))
  {
    attach_mud_event(new_mud_event(eSUPREME_STYLE_ATTACK, ch, NULL), 18 * PASSES_PER_SEC);

    if (FIGHTING(ch) && valid_fight_cond(ch, FALSE))
    {
      send_to_char(ch, "Your supreme style opens an extra attack!\r\n");
      act("$n's supreme style opens an extra attack!", FALSE, ch, 0, 0, TO_ROOM);
      hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, ATTACK_TYPE_PRIMARY);
    }
  }

  /* eldritch blast is incredibly finnicky and complex so to make it more manageable
    players can use autoblast. Autoblast is neat and the best way to get the full
    mileage out of striking-type casters. In this case we assume if the player
    is blasting they are using ranged. Otherwise if they're blasting and using
    hideous blow, they are doing melee. */
  if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTOBLAST) && HAS_FEAT(ch, FEAT_ELDRITCH_BLAST) &&
      GET_ELDRITCH_SHAPE(ch) != WARLOCK_HIDEOUS_BLOW)
  {
    ranged_attacks += bonus_mainhand_attacks;
    /* mounted archery requires a feat or you receive 4 penalty to attack rolls */
    if (RIDING(ch) && !IS_NPC(ch))
    {
      if (!HAS_FEAT(ch, FEAT_MOUNTED_ARCHERY))
        penalty -= 4;
    }

    /* Display Modes, not actually firing */
    if (mode == RETURN_NUM_ATTACKS)
    {
      return ranged_attacks;
    }
    else if (mode == DISPLAY_ROUTINE_POTENTIAL)
    {
      for (i = 0; i <= ranged_attacks; i++)
      {
        send_to_char(ch, "Eldritch Blast #%d, Attack Bonus: %d; Damage: %dd6\r\n", i + 1,
                     compute_attack_bonus(ch, ch, ATTACK_TYPE_RANGED) + penalty,
                     HAS_FEAT(ch, FEAT_ELDRITCH_BLAST) + HAS_FEAT(ch, FEAT_EPIC_ELDRITCH_BLAST));
      }
      return ranged_attacks;
    }

    /** BEGIN ELDRITCH BLAST COMBAT EXECUTION ROUTINE **/

    for (i = 0; i <= ranged_attacks; i++)
    { /* check phase for corresponding attack */
      /* phase 1: 1 4 7 10 13
       * phase 2: 2 5 8 11 14
       * phase 3: 3 6 9 12 15 */
      perform_attack = FALSE;
      switch (i)
      {
      case 1:
      case 4:
      case 7:
      case 10:
      case 13:
        if (phase == PHASE_0 || phase == PHASE_1)
        {
          perform_attack = TRUE;
        }
        break;
      case 2:
      case 5:
      case 8:
      case 11:
      case 14:
        if (phase == PHASE_0 || phase == PHASE_2)
        {
          perform_attack = TRUE;
        }
        break;
      case 3:
      case 6:
      case 9:
      case 12:
      case 15:
        if (phase == PHASE_0 || phase == PHASE_3)
        {
          perform_attack = TRUE;
        }
        break;
      }
      if (perform_attack)
      { /* correct phase for this attack? */

        call_magic(ch, FIGHTING(ch), NULL, WARLOCK_ELDRITCH_BLAST, 0, GET_WARLOCK_LEVEL(ch),
                   CAST_INNATE);
      }
    }

    /* that is it, all done with eldritch blast-related combat! */
    return 0;
  }

  /* how do we know if we are in "ranged" or "melee" combat?  the current solution
   is simply to see if you are qualified to perform a ranged attack, if so, execute
   and then exit.  Otherwise you will fall through and perform a melee attack
   (unless you have a ranged weapon equipped, in which case exit) */

  if (mode == NORMAL_ATTACK_ROUTINE && GROUP(ch))
  {
    int formation_attack = can_fire_ammo(ch, TRUE) ? ATTACK_TYPE_RANGED : ATTACK_TYPE_PRIMARY;
    struct obj_data *formation_weapon = get_wielded(ch, formation_attack);
    if (IS_WILDSHAPED(ch) || IS_MORPHED(ch))
      formation_weapon = NULL;
    if (!formation_allows_attack(ch,
                                 IS_NPC(ch) && MOB_FLAGGED(ch, MOB_RANGED_ATTACK)
                                     ? ATTACK_TYPE_RANGED
                                     : formation_attack,
                                 formation_weapon))
    {
      if (!IS_NPC(ch) && (phase == PHASE_1 || phase == 0))
        send_to_char(ch, "You cannot use that attack from the %s row.\r\n",
                     formation_row_name(get_formation_row(ch)));
      return 0;
    }
  }

  /* -- Process ranged attacks, determine base number of attacks irregardless of
   * whether ch is in combat or not ------ */
  if (can_fire_ammo(ch, TRUE))
  {
    if (mode == NORMAL_ATTACK_ROUTINE && !IS_NPC(ch) &&
        (!is_throwing_weapon(ch, is_using_ranged_weapon(ch, TRUE)) ||
         throwing_allows_full_attack(ch)))
    {
      int quick_draw_speed_bonus = get_ranger_attack_speed_bonus(ch);
      if (quick_draw_speed_bonus > 0 && rand_number(1, 100) <= quick_draw_speed_bonus)
      {
        ranged_attacks++;
        attacks_at_max_bab++;
        send_to_char(ch, "Your Quick Draw speed grants you an extra ranged attack this round!\r\n");
      }
    }

    ranged_attacks += bonus_mainhand_attacks;

    /* Rapidshot mode gives an extra attack, but with a penalty to all attacks. */
    if (AFF_FLAGGED(ch, AFF_RAPID_SHOT) && HAS_FEAT(ch, FEAT_RAPID_SHOT) &&
        is_action_available(ch, atMOVE, FALSE) && !AFF_FLAGGED(ch, AFF_STAGGERED) &&
        (!is_throwing_weapon(ch, is_using_ranged_weapon(ch, TRUE)) ||
         throwing_allows_full_attack(ch)))
    {
      penalty -= 2;
      ranged_attacks++;
      attacks_at_max_bab++; /* we have to drop this if this isn't a ranged attack! */
      drop_an_attack_at_max_bab++;

      if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_EPIC_MANYSHOT))
      {
        ranged_attacks++;
        attacks_at_max_bab++; /* we have to drop this if this isn't a ranged attack! */
        drop_an_attack_at_max_bab++;
      }
    }
  }
  if (is_throwing_weapon(ch, is_using_ranged_weapon(ch, TRUE)) && !throwing_allows_full_attack(ch))
    ranged_attacks = 1;

  /* -- finished processing base number of attacks and BAB for ranged -- */

  /* Ranged attacker, lets process some penalties, etc. then start *processing*
   * Note:  This is not a display-info mode, so unique modifications to actual
   * combat are included here as opposed to above calculations */
  if (can_fire_ammo(ch, TRUE) && FIRING(ch) && mode == NORMAL_ATTACK_ROUTINE)
  {
    /* mounted archery requires a feat or you receive 4 penalty to attack rolls */
    if (RIDING(ch) && !IS_NPC(ch))
    {
      if (!HAS_FEAT(ch, FEAT_MOUNTED_ARCHERY))
        penalty -= 4;
    }

    hand_crossbow_offhand_attacks(ch, mode, phase, penalty);

    /** BEGIN RANGED COMBAT EXECUTION ROUTINE **/

    for (i = 0; i <= ranged_attacks; i++)
    { /* check phase for corresponding attack */
      /* phase 1: 1 4 7 10 13
       * phase 2: 2 5 8 11 14
       * phase 3: 3 6 9 12 15 */
      perform_attack = FALSE;
      switch (i)
      {
      case 1:
      case 4:
      case 7:
      case 10:
      case 13:
        if (phase == PHASE_0 || phase == PHASE_1)
        {
          perform_attack = TRUE;
        }
        break;
      case 2:
      case 5:
      case 8:
      case 11:
      case 14:
        if (phase == PHASE_0 || phase == PHASE_2)
        {
          perform_attack = TRUE;
        }
        break;
      case 3:
      case 6:
      case 9:
      case 12:
      case 15:
        if (phase == PHASE_0 || phase == PHASE_3)
        {
          perform_attack = TRUE;
        }
        break;
      }
      if (perform_attack)
      { /* correct phase for this attack? */
        if (can_fire_ammo(ch, FALSE) && FIGHTING(ch))
        {
          ch->char_specials.manyshot_pending = i == 1 && (phase == PHASE_0 || phase == PHASE_1) &&
                                               is_action_available(ch, atMOVE, FALSE) &&
                                               !AFF_FLAGGED(ch, AFF_STAGGERED);
          /* FIRE! PEW-PEW!! */
          wpn_reload_status =
              hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, penalty, ATTACK_TYPE_RANGED);

          /* Quick Draw: chance to immediately make an extra ranged attack */
          if (wpn_reload_status != HIT_NEED_RELOAD)
          {
            int qd_chance = get_ranger_quick_draw_proc_chance(ch);
            if (!AFF_FLAGGED(ch, AFF_STAGGERED) && qd_chance > 0 &&
                (!is_throwing_weapon(ch, is_using_ranged_weapon(ch, TRUE)) ||
                 throwing_allows_full_attack(ch)) &&
                rand_number(1, 100) <= qd_chance && can_fire_ammo(ch, TRUE))
            {
              send_to_char(ch, "Your Quick Draw lets you snap off an extra shot!\r\n");
              act("$n snaps off an extra shot with lightning speed!", FALSE, ch, 0, 0, TO_ROOM);
              /* Extra shot uses the same current penalty to avoid inflating attack bonus */
              hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, penalty, ATTACK_TYPE_RANGED);
            }
          }

          /* here is our auto-reload system for xbows, etc */
          if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTORELOAD))
          {
            auto_reload_weapon(ch, TRUE);
          }

          if (wpn_reload_status != HIT_NEED_RELOAD)
            try_repeater_bonus_attack(ch, penalty);

          /* bail if our hit() caused a need-reload return value */
          if (wpn_reload_status == HIT_NEED_RELOAD)
            return 0;
        }
        else
        {
          /* we can't fire an arrow, we are NOT in silent-mode so the
           reason we are exiting ranged combat should be announced via
           can_fire_ammo() */
          if (!THROWING(ch) && !ranged_weapon_melee_type(ch, get_wielded(ch, ATTACK_TYPE_PRIMARY)))
            stop_fighting(ch);
          FIRING(ch) = FALSE;
          return 0;
        }
      }
      /* Walk skipped phases too, so each attack keeps its proper iterative bonus. */
      if (i > 0)
      {
        if (attacks_at_max_bab > 0)
          attacks_at_max_bab--;
        else
          penalty -= 5;
      }
    }

    /** COMPLETED RANGED COMBAT EXECUTION ROUTINE **/

    /* cleanup and/or related processes ranged-related */

    /* in case your very last ranged attack above leaves you not able to
       fire, we will send one more message here using can_fire_ammo
       with silent-mode off */
    if (!can_fire_ammo(ch, FALSE))
    {
      if (!THROWING(ch) && !ranged_weapon_melee_type(ch, get_wielded(ch, ATTACK_TYPE_PRIMARY)))
        stop_fighting(ch);
      FIRING(ch) = FALSE;
    }

    /* that is it, all done with ranged combat! */
    return 0;

    /* Display Modes, not actually firing, how many attacks? */
  }
  else if (mode == RETURN_NUM_ATTACKS && is_using_ranged_weapon(ch, TRUE) &&
           !ranged_weapon_melee_type(ch, is_using_ranged_weapon(ch, TRUE)))
  {
    return ranged_attacks + hand_crossbow_offhand_attacks(ch, mode, phase, penalty);

    /* Display Modes, not actually firing, show our routines full POWAH! */
  }
  else if (mode == DISPLAY_ROUTINE_POTENTIAL && is_using_ranged_weapon(ch, TRUE) &&
           !ranged_weapon_melee_type(ch, is_using_ranged_weapon(ch, TRUE)))
  {
    hand_crossbow_offhand_attacks(ch, mode, phase, penalty);
    show_ranged_attack_details(ch, FIGHTING(ch), get_wielded(ch, ATTACK_TYPE_RANGED), FALSE);
    while (ranged_attacks > 0)
    {
      /* display hitroll bonus */
      send_to_char(ch, "Ranged Attack Bonus:  %d; ",
                   compute_attack_bonus(ch, ch, ATTACK_TYPE_RANGED) + penalty);
      /* display damage bonus */
      compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_RANGED, FALSE,
                         ATTACK_TYPE_RANGED, 0);

      if (attacks_at_max_bab > 0)
        attacks_at_max_bab--;
      else
        penalty -= 5;

      ranged_attacks--;
    }

    if (!can_fire_ammo(ch, TRUE))
    {
      send_to_char(ch, "You are not prepared to fire your weapon:  ");
      can_fire_ammo(ch, FALSE); /* sends message why */
    }

    return 0;
  }
  /***/
  if (drop_an_attack_at_max_bab) /*cleanup for ranged*/
    attacks_at_max_bab -= drop_an_attack_at_max_bab;
  /***/
  /*  End ranged attacks ---------------------------------------------------- */

  /************************/
  /* Process Melee Attacks -------------------------------------------------- */
  // melee: now lets determine base attack(s) and resulting possible penalty
  dual = is_dual_wielding(ch) && !VITAL_STRIKING(ch); // trelux or has off-hander equipped
  dragon_disciple_natural_routine = HAS_FEAT(ch, FEAT_CLAWS_AND_BITE) &&
                                    !GET_EQ(ch, WEAR_WIELD_1) && !GET_EQ(ch, WEAR_WIELD_2H) &&
                                    !GET_EQ(ch, WEAR_WIELD_OFFHAND);

  /* we are going to exit melee combat if we are somehow wielding a ranged
             weapon here */
  wielded = is_using_ranged_weapon(ch, TRUE);
  if (wielded && !ranged_weapon_melee_type(ch, wielded))
  {
    send_to_char(ch, "You can not use a ranged weapon in melee combat: ");
    can_fire_ammo(ch, FALSE); /* we are using the function to report why! */

    /* check for message on reloading weapons such as xbow */
    if (is_reloading_weapon(ch, wielded, TRUE))
    {
      if (!weapon_is_loaded(ch, wielded, FALSE))
      {
        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_AUTORELOAD))
        {
          auto_reload_weapon(ch, TRUE);
        }
      }
    }

    return 0;
  }

  if (monster_uses_natural_routine(ch))
    return monster_natural_routine(ch,mode,phase,FALSE);

  if (dual)
  {                  /*default of one offhand attack for everyone*/
    numAttacks += 2; /* mainhand + offhand */
    // dual wielding penalty now applied in compute_attack_bonus
    if (mode == NORMAL_ATTACK_ROUTINE)
    { // normal attack routine
      if (valid_fight_cond(ch, FALSE))
        if (phase == PHASE_0 || phase == PHASE_1)
          hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, penalty,
              ATTACK_TYPE_PRIMARY); /* whack with mainhand */
      if (valid_fight_cond(ch, FALSE))
        if (phase == PHASE_0 || phase == PHASE_2)
          hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, penalty * 2,
              ATTACK_TYPE_OFFHAND); /* whack with offhand */
                                    // display attack routine
    }
    else if (mode == DISPLAY_ROUTINE_POTENTIAL)
    {
      /* display hitroll bonus */
      send_to_char(ch, "Mainhand, Attack Bonus:  %d; ",
                   compute_attack_bonus(ch, ch, ATTACK_TYPE_PRIMARY));
      /* display damage bonus */
      compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_PRIMARY, FALSE,
                         ATTACK_TYPE_PRIMARY, 0);
      /* display hitroll bonus */
      send_to_char(ch, "Offhand, Attack Bonus:  %d; ",
                   compute_attack_bonus(ch, ch, ATTACK_TYPE_OFFHAND));
      /* display damage bonus */
      compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_OFFHAND, FALSE,
                         ATTACK_TYPE_OFFHAND, 0);
    }
  }
  else
  {
    // not dual wielding
    if (!dragon_disciple_natural_routine)
      numAttacks++; // default of one attack for everyone

    if (mode == NORMAL_ATTACK_ROUTINE && !dragon_disciple_natural_routine)
    { // normal attack routine
      if (valid_fight_cond(ch, FALSE))
        if (phase == PHASE_0 || phase == PHASE_1)
          hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, penalty, ATTACK_TYPE_PRIMARY);
    }
    else if (mode == DISPLAY_ROUTINE_POTENTIAL && !dragon_disciple_natural_routine)
    {
      /* display hitroll bonus */
      send_to_char(ch, "Mainhand, Attack Bonus:  %d; ",
                   compute_attack_bonus(ch, ch, ATTACK_TYPE_PRIMARY) + penalty);
      /* display damage bonus */
      compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_PRIMARY, FALSE,
                         ATTACK_TYPE_PRIMARY, 0);
    }
  }

  /* haste or equivalent? */
  if (!dragon_disciple_natural_routine && !VITAL_STRIKING(ch) &&
      (AFF_FLAGGED(ch, AFF_HASTE) || final_batch_fervor(ch, FERVOR_ATTACK) || (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_BLINDING_SPEED)) ||
       has_speed_weapon(ch)))
  {
    numAttacks++;
    if (mode == NORMAL_ATTACK_ROUTINE)
    { // normal attack routine
      attacks_at_max_bab--;
      if (valid_fight_cond(ch, FALSE))
        if (phase == PHASE_0 || ((phase == PHASE_2) && numAttacks == 2) ||
            ((phase == PHASE_3) && numAttacks == 3))
          hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, penalty, ATTACK_TYPE_PRIMARY);
    }
    else if (mode == DISPLAY_ROUTINE_POTENTIAL)
    {
      /* display hitroll bonus */
      send_to_char(ch, "Mainhand (Haste), Attack Bonus:  %d; ",
                   compute_attack_bonus(ch, ch, ATTACK_TYPE_PRIMARY) + penalty);
      /* display damage bonus */
      compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_PRIMARY, FALSE,
                         ATTACK_TYPE_PRIMARY, 0);
    }
  }

  if (HAS_EVOLUTION(ch, EVOLUTION_BITE))
  {
    numAttacks++;
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_BITE, DAM_PUNCTURE);
    if (GET_CONSECUTIVE_HITS(ch) > 0)
    {
      if (FIGHTING(ch))
      {
        if (HAS_EVOLUTION(ch, EVOLUTION_BLEED))
        {
          apply_evolution_bleed(FIGHTING(ch));
        }
        if (HAS_EVOLUTION(ch, EVOLUTION_TRIP) && GET_SIZE(FIGHTING(ch)) <= GET_SIZE(ch))
        {
          perform_knockdown(ch, FIGHTING(ch), SKILL_TRIP, false, false);
        }
      }
    }
    GET_CONSECUTIVE_HITS(ch) = 0;
  }
  if (dragon_disciple_natural_routine)
  {
    int bite_dam = 0;

    numAttacks += 3;
    perform_natural_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_CLAWS, 3, FALSE);
    perform_natural_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_CLAWS, 3, FALSE);
    bite_dam = perform_natural_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_BITE, 1, FALSE);

    if (mode == NORMAL_ATTACK_ROUTINE && bite_dam > 0 && FIGHTING(ch) &&
        CLASS_LEVEL(ch, CLASS_DRAGON_DISCIPLE) >= 6)
    {
      epic_destiny_hostile_packet(ch, FIGHTING(ch), dice(1, 6), SPELL_DRACONIC_BLOODLINE_BREATHWEAPON,
             draconic_heritage_energy_types[GET_BLOODLINE_SUBTYPE(ch)],
             ATTACK_TYPE_PRIMARY_EVO_BITE);
    }
  }
  if (has_feral_mutagen_active(ch))
  {
    numAttacks += 3;
    perform_feral_mutagen_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_CLAWS, 3);
    perform_feral_mutagen_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_CLAWS, 3);
    perform_feral_mutagen_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_BITE, 3);

    if (MONK_TYPE(ch) && monk_gear_ok(ch) && AFF_FLAGGED(ch, AFF_FLURRY_OF_BLOWS))
    {
      if (has_feral_combat_training_for_attack(ch, ATTACK_TYPE_PRIMARY_EVO_CLAWS))
      {
        numAttacks++;
        perform_feral_mutagen_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_CLAWS, 4);
      }
      if (has_feral_combat_training_for_attack(ch, ATTACK_TYPE_PRIMARY_EVO_BITE))
      {
        numAttacks++;
        perform_feral_mutagen_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_BITE, 4);
      }
    }
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_CLAWS))
  {
    numAttacks += 2;
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_CLAWS, DAM_SLICE);
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_CLAWS, DAM_SLICE);

    if (FIGHTING(ch))
    {
      if (HAS_EVOLUTION(ch, EVOLUTION_BLEED) && GET_CONSECUTIVE_HITS(ch) > 0)
      {
        apply_evolution_bleed(FIGHTING(ch));
      }
      if (GET_CONSECUTIVE_HITS(ch) >= 2 && HAS_EVOLUTION(ch, EVOLUTION_REND))
      {
        GET_CONSECUTIVE_HITS(ch) = 0;
        numAttacks++;
        perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_REND, DAM_SLICE);
        if (FIGHTING(ch) && HAS_EVOLUTION(ch, EVOLUTION_BLEED) && GET_CONSECUTIVE_HITS(ch) > 0)
        {
          apply_evolution_bleed(FIGHTING(ch));
        }
      }
    }
    GET_CONSECUTIVE_HITS(ch) = 0;
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_HOOVES))
  {
    numAttacks += 2;
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_HOOVES, DAM_BLUDGEON);
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_HOOVES, DAM_BLUDGEON);
    if (FIGHTING(ch))
    {
      if (GET_CONSECUTIVE_HITS(ch) >= 2)
      {
        numAttacks++;
        perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_TRAMPLE, DAM_BLUDGEON);
      }
    }
    GET_CONSECUTIVE_HITS(ch) = 0;
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_PINCERS))
  {
    numAttacks += 2;
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_PINCERS, DAM_BLUDGEON);
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_PINCERS, DAM_BLUDGEON);
    if (FIGHTING(ch) && HAS_EVOLUTION(ch, EVOLUTION_BLEED) && GET_CONSECUTIVE_HITS(ch) > 0)
    {
      apply_evolution_bleed(FIGHTING(ch));
    }
    GET_CONSECUTIVE_HITS(ch) = 0;
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_STING))
  {
    numAttacks++;
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_STING, DAM_PUNCTURE);
    if (FIGHTING(ch) && HAS_EVOLUTION(ch, EVOLUTION_POISON) && GET_CONSECUTIVE_HITS(ch) > 0)
    {
      apply_evolution_poison(ch, FIGHTING(ch));
    }
    GET_CONSECUTIVE_HITS(ch) = 0;
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_TAIL_SLAP))
  {
    numAttacks++;
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_TAIL_SLAP, DAM_BLUDGEON);
    GET_CONSECUTIVE_HITS(ch) = 0;
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_TENTACLE))
  {
    numAttacks++;
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_TENTACLE, DAM_BLUDGEON);
    GET_CONSECUTIVE_HITS(ch) = 0;
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_WING_BUFFET))
  {
    numAttacks += 2;
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_WING_BUFFET, DAM_BLUDGEON);
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_WING_BUFFET, DAM_BLUDGEON);
    if (FIGHTING(ch) && GET_SIZE(FIGHTING(ch)) < GET_SIZE(ch))
    {
      perform_knockdown(ch, FIGHTING(ch), EVOLUTION_WING_BUFFET_EFFECT, false, false);
    }
    GET_CONSECUTIVE_HITS(ch) = 0;
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_GORE))
  {
    numAttacks++;
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_GORE, DAM_PUNCTURE);
    if (FIGHTING(ch) && HAS_EVOLUTION(ch, EVOLUTION_BLEED) && GET_CONSECUTIVE_HITS(ch) > 0)
    {
      apply_evolution_bleed(FIGHTING(ch));
    }
    GET_CONSECUTIVE_HITS(ch) = 0;
  }
  if (HAS_EVOLUTION(ch, EVOLUTION_RAKE) && GRAPPLE_TARGET(ch))
  {
    numAttacks += 2;
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_RAKE, DAM_SLICE);
    perform_evolution_attack(ch, mode, phase, ATTACK_TYPE_PRIMARY_EVO_RAKE, DAM_SLICE);
    if (FIGHTING(ch) && HAS_EVOLUTION(ch, EVOLUTION_BLEED) && GET_CONSECUTIVE_HITS(ch) > 0)
    {
      apply_evolution_bleed(FIGHTING(ch));
    }
    GET_CONSECUTIVE_HITS(ch) = 0;
  }

  // execute the calculated attacks from above
  if (VITAL_STRIKING(ch) || dragon_disciple_natural_routine)
    bonus_mainhand_attacks = 0;

  int j = 0;
  bool sweeping_strike_used = FALSE; /* Track if we've used sweeping strike this round */

  for (i = 0; i < bonus_mainhand_attacks; i++)
  {
    numAttacks++;
    j = numAttacks + i;
    perform_attack = FALSE;
    switch (j)
    {
    case 1:
    case 4:
    case 7:
    case 10:
    case 13:
      if (phase == PHASE_0 || phase == PHASE_1)
      {
        perform_attack = TRUE;

        /* Monk sweeping strike: auto-trip on first flurry attack when both sweeping strike and flurry are enabled (10% chance) */
        if (!sweeping_strike_used && i == 0 && MONK_TYPE(ch) &&
            AFF_FLAGGED(ch, AFF_FLURRY_OF_BLOWS) && PRF_FLAGGED(ch, PRF_SWEEPING_STRIKE) &&
            has_perk(ch, PERK_MONK_SWEEPING_STRIKE) && FIGHTING(ch) &&
            mode == NORMAL_ATTACK_ROUTINE && dice(1, 100) <= 10) /* 10% chance */
        {
          sweeping_strike_used = TRUE;
          perform_knockdown(ch, FIGHTING(ch), SKILL_TRIP, TRUE, FALSE);
        }
        /* Monk Tiger Claw bleed: 10% chance to apply bleed on unarmed/monk weapon attacks */
        if (FIGHTING(ch) && MONK_TYPE(ch) && has_monk_tiger_claw_bleed(ch) &&
            (is_bare_handed(ch) ||
             (GET_EQ(ch, WEAR_WIELD_1) && is_monk_weapon(GET_EQ(ch, WEAR_WIELD_1)))) &&
            can_bleed(FIGHTING(ch)) && dice(1, 100) <= 10)
        {
          int bleed_dc = 10 + (MONK_TYPE(ch) / 2) + GET_WIS_BONUS(ch);
          (void)bleed_dc; /* DC computed for future use or debugging */
          if (!savingthrow(ch, FIGHTING(ch), SAVING_FORT, 0, CAST_INNATE, MONK_TYPE(ch), NOSCHOOL))
          {
            struct affected_type af;
            new_affect(&af);
            af.spell = SKILL_TIGER_CLAW;
            af.duration = 3;
            af.modifier = dice(1, 4);
            SET_BIT_AR(af.bitvector, AFF_BLEED);
            legendary_condition_origin(&af, ch);
            affect_join(FIGHTING(ch), &af, FALSE, FALSE, FALSE, FALSE);
            send_to_char(ch, "\tR[Tiger Claw Bleed!]\tn\r\n");
            send_to_char(FIGHTING(ch), "\tR[You begin to bleed from vicious strikes!]\tn\r\n");
          }
        }
      }
      break;
    case 2:
    case 5:
    case 8:
    case 11:
    case 14:
      if (phase == PHASE_0 || phase == PHASE_2)
      {
        perform_attack = TRUE;
      }
      break;
    case 3:
    case 6:
    case 9:
    case 12:
    case 15:
      if (phase == PHASE_0 || phase == PHASE_3)
      {
        perform_attack = TRUE;
      }
      break;
    }

    if (perform_attack)
    {
      if (attacks_at_max_bab > 0)
        attacks_at_max_bab--; /* like monks flurry */
      else
        penalty -= 5; /* everyone gets -5 penalty per bonus attack by mainhand */

      if (FIGHTING(ch) && mode == NORMAL_ATTACK_ROUTINE)
      { // normal attack routine
        update_pos(FIGHTING(ch));
        if (valid_fight_cond(ch, FALSE))
        {
          hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, penalty, ATTACK_TYPE_PRIMARY);
        }
      }
    }

    /* Display attack routine. */
    if (mode == DISPLAY_ROUTINE_POTENTIAL)
    {
      /* we have to account for perform-attack not being called since this is just a display */
      int spec_hand = compute_attack_bonus(ch, ch, ATTACK_TYPE_PRIMARY) + penalty;
      if (!perform_attack)
        spec_hand -= 5;

      /* display hitroll bonus */
      send_to_char(ch, "Mainhand Bonus %d, Attack Bonus:  %d; ", i + 1, spec_hand);
      /* display damage bonus */
      compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_PRIMARY, FALSE,
                         ATTACK_TYPE_PRIMARY, 0);
    }
  } /* end for loop */

  /*additional off-hand attacks*/
  if (dual)
  {
    if (!IS_NPC(ch) && is_skilled_dualer(ch, MODE_IMP_2_WPN))
    { /* improved 2-weapon fighting */
      numAttacks++;
      if (mode == NORMAL_ATTACK_ROUTINE)
      { // normal attack routine
        if (valid_fight_cond(ch, FALSE))
          if (phase == PHASE_0 ||
              ((phase == PHASE_1) && ((numAttacks == 1) || (numAttacks == 4) || (numAttacks == 7) ||
                                      (numAttacks == 10) || (numAttacks == 13))) ||
              ((phase == PHASE_2) && ((numAttacks == 2) || (numAttacks == 5) || (numAttacks == 8) ||
                                      (numAttacks == 11) || (numAttacks == 14))) ||
              ((phase == PHASE_1) && ((numAttacks == 3) || (numAttacks == 6) || (numAttacks == 9) ||
                                      (numAttacks == 12) || (numAttacks == 15))))
            hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, TWO_WPN_PNLTY,
                ATTACK_TYPE_OFFHAND);
      }
      else if (mode == DISPLAY_ROUTINE_POTENTIAL)
      {
        /* display hitroll bonus */
        send_to_char(ch, "Offhand (Improved 2 Weapon Fighting), Attack Bonus:  %d; ",
                     compute_attack_bonus(ch, ch, ATTACK_TYPE_OFFHAND) + TWO_WPN_PNLTY);
        /* display damage bonus */
        compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_OFFHAND, FALSE,
                           ATTACK_TYPE_OFFHAND, 0);
      }
    }

    if (!IS_NPC(ch) && is_skilled_dualer(ch, MODE_GREAT_2_WPN))
    { /* greater two weapon fighting */
      numAttacks++;
      if (mode == NORMAL_ATTACK_ROUTINE)
      { // normal attack routine
        if (valid_fight_cond(ch, FALSE))
          if (phase == PHASE_0 ||
              ((phase == PHASE_1) && ((numAttacks == 1) || (numAttacks == 4) || (numAttacks == 7) ||
                                      (numAttacks == 10) || (numAttacks == 13))) ||
              ((phase == PHASE_2) && ((numAttacks == 2) || (numAttacks == 5) || (numAttacks == 8) ||
                                      (numAttacks == 11) || (numAttacks == 14))) ||
              ((phase == PHASE_1) && ((numAttacks == 3) || (numAttacks == 6) || (numAttacks == 9) ||
                                      (numAttacks == 12) || (numAttacks == 15))))

            hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, GREAT_TWO_PNLY,
                ATTACK_TYPE_OFFHAND);
      }
      else if (mode == DISPLAY_ROUTINE_POTENTIAL)
      {
        /* display hitroll bonus */
        send_to_char(ch, "Offhand (Great 2 Weapon Fighting), Attack Bonus:  %d; ",
                     compute_attack_bonus(ch, ch, ATTACK_TYPE_OFFHAND) + GREAT_TWO_PNLY);
        /* display damage bonus */
        compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_OFFHAND, FALSE,
                           ATTACK_TYPE_OFFHAND, 0);
      }
    }

    /* Wilderness Warrior Two-Weapon Fighting: 10% chance for extra off-hand attack */
    if (!IS_NPC(ch) && has_perk(ch, PERK_RANGER_WW_TWO_WEAPON_FIGHTING) && dice(1, 100) <= 10)
    {
      numAttacks++;
      if (mode == NORMAL_ATTACK_ROUTINE)
      {
        if (valid_fight_cond(ch, FALSE))
          if (phase == PHASE_0 ||
              ((phase == PHASE_1) && ((numAttacks == 1) || (numAttacks == 4) || (numAttacks == 7) ||
                                      (numAttacks == 10) || (numAttacks == 13))) ||
              ((phase == PHASE_2) && ((numAttacks == 2) || (numAttacks == 5) || (numAttacks == 8) ||
                                      (numAttacks == 11) || (numAttacks == 14))) ||
              ((phase == PHASE_1) && ((numAttacks == 3) || (numAttacks == 6) || (numAttacks == 9) ||
                                      (numAttacks == 12) || (numAttacks == 15))))
          {
            send_to_char(ch, "\tG[Wilderness Warrior TWF!]\tn\r\n");
            hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, TWO_WPN_PNLTY,
                ATTACK_TYPE_OFFHAND);
          }
      }
      else if (mode == DISPLAY_ROUTINE_POTENTIAL)
      {
        send_to_char(ch, "Offhand (WW Two-Weapon Fighting - 10%% proc), Attack Bonus:  %d; ",
                     compute_attack_bonus(ch, ch, ATTACK_TYPE_OFFHAND) + TWO_WPN_PNLTY);
        compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_OFFHAND, FALSE,
                           ATTACK_TYPE_OFFHAND, 0);
      }
    }

    /* Greater Wilderness Warrior Two-Weapon Fighting: another 10% chance for extra off-hand attack */
    if (!IS_NPC(ch) && has_perk(ch, PERK_RANGER_GREATER_WW_TWO_WEAPON_FIGHTING) &&
        dice(1, 100) <= 10)
    {
      numAttacks++;
      if (mode == NORMAL_ATTACK_ROUTINE)
      {
        if (valid_fight_cond(ch, FALSE))
          if (phase == PHASE_0 ||
              ((phase == PHASE_1) && ((numAttacks == 1) || (numAttacks == 4) || (numAttacks == 7) ||
                                      (numAttacks == 10) || (numAttacks == 13))) ||
              ((phase == PHASE_2) && ((numAttacks == 2) || (numAttacks == 5) || (numAttacks == 8) ||
                                      (numAttacks == 11) || (numAttacks == 14))) ||
              ((phase == PHASE_1) && ((numAttacks == 3) || (numAttacks == 6) || (numAttacks == 9) ||
                                      (numAttacks == 12) || (numAttacks == 15))))
          {
            send_to_char(ch, "\tG[Greater WW TWF!]\tn\r\n");
            hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, TWO_WPN_PNLTY,
                ATTACK_TYPE_OFFHAND);
          }
      }
      else if (mode == DISPLAY_ROUTINE_POTENTIAL)
      {
        send_to_char(ch,
                     "Offhand (Greater WW Two-Weapon Fighting - 10%% proc), Attack Bonus:  %d; ",
                     compute_attack_bonus(ch, ch, ATTACK_TYPE_OFFHAND) + TWO_WPN_PNLTY);
        compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_OFFHAND, FALSE,
                           ATTACK_TYPE_OFFHAND, 0);
      }
    }

    if (!IS_NPC(ch) && is_skilled_dualer(ch, MODE_EPIC_2_WPN))
    { /* perfect two weapon fighting */
      numAttacks++;
      if (mode == NORMAL_ATTACK_ROUTINE)
      { // normal attack routine
        if (valid_fight_cond(ch, FALSE))
          if (phase == PHASE_0 ||
              ((phase == PHASE_1) && ((numAttacks == 1) || (numAttacks == 4) || (numAttacks == 7) ||
                                      (numAttacks == 10) || (numAttacks == 13))) ||
              ((phase == PHASE_2) && ((numAttacks == 2) || (numAttacks == 5) || (numAttacks == 8) ||
                                      (numAttacks == 11) || (numAttacks == 14))) ||
              ((phase == PHASE_1) && ((numAttacks == 3) || (numAttacks == 6) || (numAttacks == 9) ||
                                      (numAttacks == 12) || (numAttacks == 15))))
            hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, EPIC_TWO_PNLTY,
                ATTACK_TYPE_OFFHAND);
      }
      else if (mode == DISPLAY_ROUTINE_POTENTIAL)
      {
        /* display hitroll bonus */
        send_to_char(ch, "Offhand (Epic 2 Weapon Fighting), Attack Bonus:  %d; ",
                     compute_attack_bonus(ch, ch, ATTACK_TYPE_OFFHAND) + EPIC_TWO_PNLTY);
        /* display damage bonus */
        compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_OFFHAND, FALSE,
                           ATTACK_TYPE_OFFHAND, 0);
      }
    }
  }

  if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_GOLEM) && ch->master && !IS_NPC(ch->master) &&
      has_artificer_master_construct_protocol(ch->master))
  {
    numAttacks++;
    if (mode == NORMAL_ATTACK_ROUTINE)
    {
      if (valid_fight_cond(ch, FALSE) && (phase == PHASE_0 || phase == PHASE_3))
      {
        send_to_char(ch->master, "\tW[Master Construct Protocol]\tn ");
        hit(ch, FIGHTING(ch), TYPE_UNDEFINED, DAM_RESERVED_DBC, -4, ATTACK_TYPE_PRIMARY);
      }
    }
    else if (mode == DISPLAY_ROUTINE_POTENTIAL)
    {
      send_to_char(ch, "Mainhand (Master Construct Protocol), Attack Bonus:  %d; ",
                   compute_attack_bonus(ch, ch, ATTACK_TYPE_PRIMARY) - 4);
      compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE, NO_DICEROLL, MODE_DISPLAY_PRIMARY, FALSE,
                         ATTACK_TYPE_PRIMARY, 0);
    }
  }
  return numAttacks;
}
#undef ATTACK_CAP
#undef MONK_CAP
#undef TWO_WPN_PNLTY
#undef EPIC_TWO_PNLY
#undef NORMAL_ATTACK_ROUTINE
#undef RETURN_NUM_ATTACKS
#undef DISPLAY_ROUTINE_POTENTIAL
#undef PHASE_1
#undef PHASE_2
#undef PHASE_3
#undef NPC_ATTACK_CAP

/* display condition of FIGHTING() target to ch */
/* this is deprecated with the prompt changes */
void autoDiagnose(struct char_data *ch)
{
  if (!ch) /* silly dummy check */
    return;

  struct char_data *char_fighting = NULL, *tank = NULL;
  int percent;

  char_fighting = FIGHTING(ch);

  if (char_fighting && (ch->in_room == char_fighting->in_room) && GET_HIT(char_fighting) > 0)
  {
    if ((tank = char_fighting->char_specials.fighting) && (ch->in_room == tank->in_room))
    {
      if (!IS_NPC(ch) && !PRF_FLAGGED(ch, PRF_COMPACT))
        send_to_char(ch, "\r\n");

      send_to_char(ch, "%sT-%s%s", CCCYN(ch, C_NRM), CCNRM(ch, C_NRM),
                   (CAN_SEE(ch, tank)) ? GET_NAME(tank) : "someone");
      send_to_char(ch, "%s: ", CCCYN(ch, C_NRM));

      if (GET_MAX_HIT(tank) > 0)
        percent = (100 * GET_HIT(tank)) / GET_MAX_HIT(tank);
      else
        percent = -1;

      if (percent >= 100)
      {
        send_to_char(ch, CBWHT(ch, C_NRM));
        send_to_char(ch, "excellent");
      }
      else if (percent >= 95)
      {
        send_to_char(ch, CCNRM(ch, C_NRM));
        send_to_char(ch, "few scratches");
      }
      else if (percent >= 75)
      {
        send_to_char(ch, CBGRN(ch, C_NRM));
        send_to_char(ch, "small wounds");
      }
      else if (percent >= 55)
      {
        send_to_char(ch, CBBLK(ch, C_NRM));
        send_to_char(ch, "few wounds");
      }
      else if (percent >= 35)
      {
        send_to_char(ch, CBMAG(ch, C_NRM));
        send_to_char(ch, "nasty wounds");
      }
      else if (percent >= 15)
      {
        send_to_char(ch, CBBLU(ch, C_NRM));
        send_to_char(ch, "pretty hurt");
      }
      else if (percent >= 1)
      {
        send_to_char(ch, CBRED(ch, C_NRM));
        send_to_char(ch, "awful");
      }
      else
      {
        send_to_char(ch, CBFRED(ch, C_NRM));
        send_to_char(ch, "bleeding, close to death");
        send_to_char(ch, CCNRM(ch, C_NRM));
      }
    } // end tank

    send_to_char(ch, "%s     E-%s%s", CBCYN(ch, C_NRM), CCNRM(ch, C_NRM),
                 (CAN_SEE(ch, char_fighting)) ? GET_NAME(char_fighting) : "someone");

    send_to_char(ch, "%s: ", CBCYN(ch, C_NRM));

    if (GET_MAX_HIT(char_fighting) > 0)
      percent = (100 * GET_HIT(char_fighting)) / GET_MAX_HIT(char_fighting);
    else
      percent = -1;
    if (percent >= 100)
    {
      send_to_char(ch, CBWHT(ch, C_NRM));
      send_to_char(ch, "excellent");
    }
    else if (percent >= 95)
    {
      send_to_char(ch, CCNRM(ch, C_NRM));
      send_to_char(ch, "few scratches");
    }
    else if (percent >= 75)
    {
      send_to_char(ch, CBGRN(ch, C_NRM));
      send_to_char(ch, "small wounds");
    }
    else if (percent >= 55)
    {
      send_to_char(ch, CBBLK(ch, C_NRM));
      send_to_char(ch, "few wounds");
    }
    else if (percent >= 35)
    {
      send_to_char(ch, CBMAG(ch, C_NRM));
      send_to_char(ch, "nasty wounds");
    }
    else if (percent >= 15)
    {
      send_to_char(ch, CBBLU(ch, C_NRM));
      send_to_char(ch, "pretty hurt");
    }
    else if (percent >= 1)
    {
      send_to_char(ch, CBRED(ch, C_NRM));
      send_to_char(ch, "awful");
    }
    else
    {
      send_to_char(ch, CBFRED(ch, C_NRM));
      send_to_char(ch, "bleeding, close to death");
      send_to_char(ch, CCNRM(ch, C_NRM));
    }
    send_to_char(ch, "\tn\r\n");

    if (!IS_NPC(ch) && !PRF_FLAGGED(ch, PRF_COMPACT))
      send_to_char(ch, "\r\n");
  }
}

/* Fight control event.  Replaces the violence loop. */
EVENTFUNC(event_combat_round)
{
  struct char_data *ch = NULL;
  struct mud_event_data *pMudEvent = NULL;
  int phase = 0;

  /*  This is just a dummy check, but we'll do it anyway */
  if (event_obj == NULL)
    return 0;

  /*  For the sake of simplicity, we will place the event data in easily
   * referenced pointers */
  pMudEvent = (struct mud_event_data *)event_obj;
  ch = (struct char_data *)pMudEvent->pStruct;
  phase = (pMudEvent->sVariables != NULL && is_number(pMudEvent->sVariables)
               ? atoi(pMudEvent->sVariables)
               : 0);

  /* Safety check: Validate character state before processing combat */
  if (!ch || IN_ROOM(ch) == NOWHERE || GET_POS(ch) <= POS_DEAD)
    return 0;

  /* Check if character is pending extraction */
  if (!IS_NPC(ch) && PLR_FLAGGED(ch, PLR_NOTDEADYET))
    return 0;

  /* Additional check for NPCs pending extraction */
  if (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_NOTDEADYET))
    return 0;

  if ((!IS_NPC(ch) && (ch->desc != NULL && !IS_PLAYING(ch->desc))) || (FIGHTING(ch) == NULL))
  {
    if (DEBUGMODE)
    {
      send_to_char(ch, "DEBUG: RETURNING 0 FROM COMBAT EVENT.\r\n");
    }
    stop_fighting(ch);
    return 0;
  }

  if (FIGHTING(ch) == NULL)
  {
    return 0;
  }

  if (GET_POS(FIGHTING(ch)) <= POS_DEAD || GET_POS(ch) <= POS_DEAD)
  {
    stop_fighting(ch);
    return 0;
  }

  if (IN_ROOM(ch) != IN_ROOM(FIGHTING(ch)))
  {
    stop_fighting(ch);
    return 0;
  }

  if (phase == 1)
  {
    long monster_id = GET_ID(ch);
    monster_blood_rage_round(ch);
    if (find_char(monster_id) != ch || DEAD(ch) || !FIGHTING(ch)) return 0;
    GET_ATTACKS_THIS_ROUND(ch) = 0;
    ch->char_specials.repeater_bonus_checked = FALSE;
  }

  /* action queue system */
  execute_next_action(ch);
  /* execute phase */
  long combatant_id = GET_ID(ch);
  perform_violence(ch, phase);
  /* Summon breath and other attacks can kill their caster through retaliation. */
  if (find_char(combatant_id) != ch)
    return 0;
  if (phase == 3)
  {
    ch->char_specials.throw_opening_round = FALSE;
    oracle_flame_burning_turn(ch);
    if (find_char(combatant_id) != ch || DEAD(ch) ||
        (IS_NPC(ch) && MOB_FLAGGED(ch, MOB_NOTDEADYET)) ||
        (!IS_NPC(ch) && PLR_FLAGGED(ch, PLR_NOTDEADYET))) return 0;
  }

  /* Alchemist: Unstable Mutagen backlash (10% chance per round while mutagen active)
   * Perfect Mutagen capstone grants immunity to this backlash. */
  if (is_alchemist_unstable_mutagen_on(ch) && affected_by_spell(ch, SKILL_MUTAGEN) &&
      !has_alchemist_perfect_mutagen(ch))
  {
    if (rand_number(1, 100) <= 10)
    {
      int backlash = MAX(1, GET_LEVEL(ch));
      send_to_char(ch, "Your unstable mutagen backlashes, harming you!\r\n");
      act("$n winces as unstable mutagenic energies lash back.", FALSE, ch, 0, 0, TO_ROOM);
      damage(ch, ch, backlash, TYPE_UNDEFINED, DAM_RESERVED_DBC, FALSE);
    }
  }

  /* set the next phase */
  if (pMudEvent->sVariables != NULL)
    sprintf(pMudEvent->sVariables, "%d",
            (atoi(pMudEvent->sVariables) < 3 ? atoi(pMudEvent->sVariables) + 1 : 1));

  return 2 RL_SEC; /* 6 second rounds, hack! */
}

void handle_cleave(struct char_data *ch)
{
  struct char_data *tch = NULL;
  bool found = false;

  /* find target */
  if (!ch || IN_ROOM(ch) == NOWHERE || !FIGHTING(ch))
    return;
  if (AFF_FLAGGED(ch, AFF_STAGGERED))
    return;

  for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
  {
    if (is_player_grouped(tch, ch))
      continue;
    if (tch == ch)
      continue;
    if (FIGHTING(ch) == tch)
      continue;
    if (!FIGHTING(tch) || !is_player_grouped(FIGHTING(tch), ch))
      continue;
    found = true;
    break;
  }

  if (!found)
    return;

  send_to_char(ch, "You cleave to %s!\r\n", (CAN_SEE(ch, tch)) ? GET_NAME(tch) : "someone");
  act("$n cleaves to $N!", TRUE, ch, 0, tch, TO_ROOM);

  /* Cleaving Strikes perk reduces penalty by +2 */
  int cleave_penalty = -4;
  if (has_berserker_cleaving_strikes(ch))
    cleave_penalty += get_berserker_cleave_bonus(ch);

  hit(ch, tch, TYPE_UNDEFINED, DAM_RESERVED_DBC, cleave_penalty,
      ATTACK_TYPE_PRIMARY); /* whack with mainhand */

  /* Great Cleave - feat or perk */
  if ((HAS_FEAT(ch, FEAT_GREAT_CLEAVE) || has_perk(ch, PERK_FIGHTER_GREAT_CLEAVE) ||
       has_berserker_cleaving_strikes(ch) || clan_enchant_wielded(ch, WEAPON_SPECAB_MIGHTY_CLEAVING)) &&
      !is_using_ranged_weapon(ch, TRUE))
  {
    send_to_char(ch, "You great cleave to %s!\r\n", (CAN_SEE(ch, tch)) ? GET_NAME(tch) : "someone");
    act("$n great cleaves to $N!", TRUE, ch, 0, tch, TO_ROOM);
    hit(ch, tch, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0,
        ATTACK_TYPE_PRIMARY); /* whack with mainhand */
  }
}

void handle_smash_defense(struct char_data *ch)
{
  struct char_data *vict = FIGHTING(ch);

  /* general dummy checks */
  if (IN_ROOM(ch) == NOWHERE || !vict || IN_ROOM(vict) != IN_ROOM(ch))
    return;

  /* some automatic disqualifiers, we will silently return from these */
  if (ROOM_FLAGGED(IN_ROOM(ch), ROOM_SINGLEFILE) && ch->next_in_room != vict &&
      vict->next_in_room != ch)
    return;
  if (MOB_FLAGGED(vict, MOB_NOKILL) || !is_mission_mob(ch, vict))
    return;
  if ((GET_SIZE(ch) - GET_SIZE(vict)) >= 2)
    return;
  if ((GET_SIZE(vict) - GET_SIZE(ch)) >= 2)
    return;
  if (GET_POS(vict) <= POS_SITTING)
    return;
  if (IS_INCORPOREAL(vict) && !is_using_ghost_touch_weapon(ch) && !IS_INCORPOREAL(ch))
    return;
  if (MOB_FLAGGED(vict, MOB_NOBASH))
    return;

  /* OK should be ok now! */
  send_to_char(ch, "\tW[Smash Defense]\tn");
  perform_knockdown(ch, vict, SKILL_BASH, true, true);

  /* tag with event to make sure this only happens once per round! */
  if (!char_has_mud_event(ch, eSMASH_DEFENSE))
  {
    attach_mud_event(new_mud_event(eSMASH_DEFENSE, ch, NULL), 6 * PASSES_PER_SEC);
  }

  return;
}

/* control the fights going on.
 * Called from combat round event. */
void perform_violence(struct char_data *ch, int phase)
{
  struct char_data *tch = NULL, *charmee;
  struct list_data *room_list = NULL;
  bool performed_spell_turn = FALSE;

  if (AFF_FLAGGED(ch,AFF_PETRIFIED)) { if (FIGHTING(ch)) stop_fighting(ch); return; }

  /* Reset combat data */
  GET_TOTAL_AOO(ch) = 0;
  if (phase == 0)
  {
    GET_ATTACKS_THIS_ROUND(ch) = 0;
    ch->char_specials.repeater_bonus_checked = FALSE;
  }
  HAS_PERFORMED_DEMORALIZING_STRIKE(ch) = FALSE;
  REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_FLAT_FOOTED);

  ch->char_specials.energy_retort_used = false;
  remove_fear_affects(ch, TRUE);

  if (FIGHTING(ch) == NULL || IN_ROOM(ch) != IN_ROOM(FIGHTING(ch)))
  {
    stop_fighting(ch);
    return;
  }

  auto_advance_mob(ch, phase);
  if (IS_NPC(ch) && !MOB_FLAGGED(ch, MOB_RANGED_ATTACK) && combat_distance(ch, FIGHTING(ch)) > 5)
    return;
  if (phase == 1 && !epic_summon_combat_turn(ch))
    return;

  if (phase == 1 || phase == 0)
  { /* make sure this doesn't happen more than once a round */
#define RETURN_NUM_ATTACKS 1
    TOTAL_DEFENSE(ch) = perform_attacks(ch, RETURN_NUM_ATTACKS, phase);
#undef RETURN_NUM_ATTACKS

    /* Once per round when your mount is hit in combat, you may attempt a Ride
     * check (as an immediate action) to negate the hit. The hit is negated if
     * your Ride check result is greater than the opponent's attack roll. */
    if (RIDING(ch) && HAS_FEAT(ch, FEAT_MOUNTED_COMBAT))
      MOUNTED_BLOCKS_LEFT(ch) = 1;
    if (RIDING(ch) && HAS_FEAT(ch, FEAT_LEGENDARY_RIDER))
      MOUNTED_BLOCKS_LEFT(ch) += 1;

    /* Blackguard: Profane Dominion - periodic damage to feared enemies */
    if (!IS_NPC(ch) && FIGHTING(ch) && has_blackguard_profane_dominion(ch))
    {
      struct char_data *vict = FIGHTING(ch);
      int profane_dom_dam = get_profane_dominion_damage(ch, vict);
      if (profane_dom_dam > 0)
      {
        act("\tD$N suffers under your profane dominion!\tn", FALSE, ch, 0, vict, TO_CHAR);
        act("\tDYou suffer under $n's profane dominion!\tn", FALSE, ch, 0, vict, TO_VICT);
        epic_destiny_hostile_packet(ch, vict, profane_dom_dam, TYPE_UNDEFINED, DAM_UNHOLY, FALSE);
      }
    }

    /* You must have at least one hand free to use this feat.
     * Once per round when you would normally be hit with an attack from a ranged
     * weapon, you may deflect it so that you take no damage from it. You must be
     * aware of the attack and not flat-footed. Attempting to deflect a ranged
     * attack doesn't count as an action. Unusually massive ranged weapons (such
     * as boulders or ballista bolts) and ranged attacks generated by natural
     * attacks or spell effects can't be deflected. */
    if (HAS_FREE_HAND(ch) && HAS_FEAT(ch, FEAT_DEFLECT_ARROWS) && has_dex_bonus_to_ac(NULL, ch))
      DEFLECT_ARROWS_LEFT(ch) = 1;

    /* once per round, while in defensive stance, we must remove this event
                   to ensure that the stalwart defender only gets ONE free knockdown
                   attempt (note: just made this time out) */
    /*
    if (char_has_mud_event(ch, eSMASH_DEFENSE)) {
      event_cancel_specific(ch, eSMASH_DEFENSE);
    }
    */

    /* autostand mechanic */
    if (ch && FIGHTING(ch) && !IS_NPC(ch) && can_stand(ch) && PRF_FLAGGED(ch, PRF_AUTO_STAND))
    {
      /* check if we can springleap out of this */
      if ((HAS_FEAT(ch, FEAT_SPRING_ATTACK) ||
           get_perk_rank(ch, PERK_FIGHTER_SPRING_ATTACK, CLASS_WARRIOR)) &&
          CLASS_LEVEL(ch, CLASS_MONK) >= 5)
      {
        do_springleap(ch, 0, 0, 0);
      }

      /* attempt to stand! checking if we can stand again in case springleap worked */
      if (can_stand(ch))
        do_stand(ch, 0, 0, 0);
    }

    if (GET_FRIGHTFUL_PRESENCE_TIMER(ch) <= 0 && (tch = FIGHTING(ch)) != NULL &&
        HAS_EVOLUTION(tch, EVOLUTION_FRIGHTFUL_PRESENCE))
    {
      if (!is_immune_mind_affecting(tch, ch, FALSE) && !is_immune_fear(tch, ch, FALSE))
      {
        if (!savingthrow_full(tch, ch, SAVING_WILL, 0, CAST_INNATE, GET_CALL_EIDOLON_LEVEL(tch),
                              ENCHANTMENT, EVOLUTION_FRIGHTFUL_EFFECT))
        {
          struct affected_type af = {0};
          new_affect(&af);
          af.spell = EVOLUTION_FRIGHTFUL_EFFECT;
          af.duration = dice(3, 6);
          SET_BIT_AR(af.bitvector, AFF_SHAKEN);
          affect_join(ch, &af, TRUE, FALSE, FALSE, FALSE);
          act("Your frightful presence causes $N to become shaken!", FALSE, tch, 0, ch, TO_CHAR);
          act("$n's frightful presence causes YOU to become shaken!", FALSE, tch, 0, ch, TO_VICT);
          act("$n's frightful presence causes $N to become shaken!", FALSE, tch, 0, ch, TO_NOTVICT);
        }
        GET_FRIGHTFUL_PRESENCE_TIMER(ch) = 50;
      }
    }
  }

  /***********************************************************/
  /* this is the "workspace" for the condensed output -zusuk */
  if (phase == 1 || phase == 0)
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
    {
      /* wordy version */
      /*
      send_to_char(ch, "Phase %d: You attacked %d times, hitting with non-melee %d times, with melee %d times, with ranged %d times.  "
                       "You were attacked %d times, shieldblocked %d times, parried %d times, dodged %d times, glanced off armor %d times, hit with %d "
                       "non-melee attacks, with %d ranged attacks and %d melee attacks.\r\n", phase,
                   CNDNSD(ch)->num_times_attacking,
                   CNDNSD(ch)->num_times_hit_targets, CNDNSD(ch)->num_times_hit_targets_melee, CNDNSD(ch)->num_times_hit_targets_ranged,
                   CNDNSD(ch)->num_times_others_attack_you, CNDNSD(ch)->num_times_shieldblock, CNDNSD(ch)->num_times_parry, CNDNSD(ch)->num_times_dodge, CNDNSD(ch)->num_times_glance, CNDNSD(ch)->num_times_hit_by_others,
                   CNDNSD(ch)->num_times_hit_by_others_ranged, CNDNSD(ch)->num_times_hit_by_others_melee);*/
      send_to_char(ch,
                   // "Phase %d:\r\n"
                   "You attacked %d times, hitting with %d attacks for \tG%d\tn damage.\r\n"
                   "You were attacked %d times, defending %d times, struck with %d attacks for "
                   "\tR%d\tn damage.\r\n",
                   //  phase,
                   CNDNSD(ch)->num_times_attacking,
                   (CNDNSD(ch)->num_times_hit_targets + CNDNSD(ch)->num_times_hit_targets_melee +
                    CNDNSD(ch)->num_times_hit_targets_ranged),
                   CNDNSD(ch)->damage_inflicted, CNDNSD(ch)->num_times_others_attack_you,
                   (CNDNSD(ch)->num_times_shieldblock + CNDNSD(ch)->num_times_parry +
                    CNDNSD(ch)->num_times_dodge + CNDNSD(ch)->num_times_glance),
                   (CNDNSD(ch)->num_times_hit_by_others +
                    CNDNSD(ch)->num_times_hit_by_others_ranged +
                    CNDNSD(ch)->num_times_hit_by_others_melee),
                   CNDNSD(ch)->damage_received);
      init_condensed_combat_data(ch);
    }
  }
  /* this is if we want to move it to different phases */
  /*
  if (phase == 2)
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
    {
      send_to_char(ch, "P2: You attacked %d times, hitting with non-melee %d times, with melee %d times, with ranged %d times.  "
                       "You were attacked %d times, shieldblocked %d times, parried %d times, dodged %d times, glanced off armor %d times, hit with %d "
                       "non-melee attacks, with %d ranged attacks and %d melee attacks.\r\n",
                   CNDNSD(ch)->num_times_attacking, CNDNSD(ch)->num_times_hit_targets, CNDNSD(ch)->num_times_hit_targets_melee, CNDNSD(ch)->num_times_hit_targets_ranged,
                   CNDNSD(ch)->num_times_others_attack_you, CNDNSD(ch)->num_times_shieldblock, CNDNSD(ch)->num_times_parry, CNDNSD(ch)->num_times_dodge, CNDNSD(ch)->num_times_glance, CNDNSD(ch)->num_times_hit_by_others,
                   CNDNSD(ch)->num_times_hit_by_others_ranged, CNDNSD(ch)->num_times_hit_by_others_melee);
      init_condensed_combat_data(ch);
    }
  }
  */
  /* this is if we want to move it to different phases */
  /*
  if (phase == 3)
  {
    if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_CONDENSED) && CNDNSD(ch))
    {
      send_to_char(ch, "P3: You attacked %d times, hitting with non-melee %d times, with melee %d times, with ranged %d times.  "
                       "You were attacked %d times, shieldblocked %d times, parried %d times, dodged %d times, glanced off armor %d times, hit with %d "
                       "non-melee attacks, with %d ranged attacks and %d melee attacks.\r\n",
                   CNDNSD(ch)->num_times_attacking, CNDNSD(ch)->num_times_hit_targets, CNDNSD(ch)->num_times_hit_targets_melee, CNDNSD(ch)->num_times_hit_targets_ranged,
                   CNDNSD(ch)->num_times_others_attack_you, CNDNSD(ch)->num_times_shieldblock, CNDNSD(ch)->num_times_parry, CNDNSD(ch)->num_times_dodge, CNDNSD(ch)->num_times_glance, CNDNSD(ch)->num_times_hit_by_others,
                   CNDNSD(ch)->num_times_hit_by_others_ranged, CNDNSD(ch)->num_times_hit_by_others_melee);
      init_condensed_combat_data(ch);
    }
  }
  */
  /* end condensed "workspace" */
  /***********************************************************/

  // if they're affected by hedging weapon, we'll throw one at our current fighting target
  throw_hedging_weapon(ch);

  if (AFF_FLAGGED(ch, AFF_PARALYZED))
  {
    if (AFF_FLAGGED(ch, AFF_FREE_MOVEMENT))
    {
      if (affected_by_spell(ch, AFFECT_MONSTER_PARALYSIS))
        affect_from_char(ch, AFFECT_MONSTER_PARALYSIS);
      REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_PARALYZED);
      send_to_char(ch, "Your free movement breaks the paralysis!\r\n");
      act("$n's free movement breaks the paralysis!", TRUE, ch, 0, 0, TO_ROOM);
    }
    else
    {
      send_to_char(ch, "You are paralyzed and unable to react!\r\n");
      act("$n seems to be paralyzed and unable to react!", TRUE, ch, 0, 0, TO_ROOM);
      return;
    }
  }

  if (get_char_affect_modifier(ch,AFFECT_MONSTER_ENTRAP,APPLY_NONE)>=2)
  { send_to_char(ch,"The binding leaves you helpless.\r\n"); return; }

  if (affected_by_spell(ch, AFFECT_MONSTER_DISTRACTION) ||
      (AFF_FLAGGED(ch, AFF_NAUSEATED) && dice(1, 4) == 1))
  {
    send_to_char(ch, "You are too nauseated to fight!\r\n");
    act("$n seems to be too nauseated to fight!", TRUE, ch, 0, 0, TO_ROOM);
    return;
  }

  if (AFF_FLAGGED(ch, AFF_DAZED))
  {
    send_to_char(ch, "You are too dazed to fight!\r\n");
    act("$n seems too dazed to fight!", TRUE, ch, 0, 0, TO_ROOM);
    return;
  }

  if (char_has_mud_event(ch, eSTUNNED))
  {
    if (AFF_FLAGGED(ch, AFF_FREE_MOVEMENT))
    {
      change_event_duration(ch, eSTUNNED, 0);
      send_to_char(ch, "Your free movement breaks the stun!\r\n");
      act("$n's free movement breaks the stun!", TRUE, ch, 0, 0, TO_ROOM);
    }
    else
    {
      send_to_char(ch, "You are stunned and unable to react!\r\n");
      act("$n seems to be stunned and unable to react!", TRUE, ch, 0, 0, TO_ROOM);
      return;
    }
  }

  /* we'll break stun here if under free-movement affect */
  if (AFF_FLAGGED(ch, AFF_STUN))
  {
    if (AFF_FLAGGED(ch, AFF_FREE_MOVEMENT))
    {
      REMOVE_BIT_AR(AFF_FLAGS(ch), AFF_STUN);
      send_to_char(ch, "Your free movement breaks the stun!\r\n");
      act("$n's free movement breaks the stun!", TRUE, ch, 0, 0, TO_ROOM);
    }
    else
    {
      send_to_char(ch, "You are stunned and unable to react!\r\n");
      act("$n seems to be stunned and unable to react!", TRUE, ch, 0, 0, TO_ROOM);
      return;
    }
  }

  /* make sure this goes after attack-stopping affects like paralyze */
  if (!MOB_CAN_FIGHT(ch))
  {
    /* this should be called in hit() but need a copy here for !fight flag */
    fight_mtrigger(ch); // fight trig
    return;
  }

  if (IS_NPC(ch) && (phase == 1))
  {
    if (GET_MOB_WAIT(ch) > 0 || HAS_WAIT(ch))
    {
      GET_MOB_WAIT(ch) -= PULSE_VIOLENCE;
    }
    else
    {
      GET_MOB_WAIT(ch) = 0;
      if ((GET_POS(ch) < POS_FIGHTING) && (GET_POS(ch) > POS_STUNNED) &&
          !AFF_FLAGGED(ch, AFF_PINNED) && GET_HIT(ch) > 0)
      {
        change_position(
            ch,
            POS_FIGHTING); /* this should be changed with event system since pos_fight is deprecated */
        attacks_of_opportunity(ch, 0);
        send_to_char(ch, "You scramble to your feet!\r\n");
        if (is_flying(ch) || AFF_FLAGGED(ch, AFF_LEVITATE))
          act("$n scrambles to $s feet then launches back into the air!", TRUE, ch, 0, 0, TO_ROOM);
        else
          act("$n scrambles to $s feet!", TRUE, ch, 0, 0, TO_ROOM);
      }
    }
  }

  /* Positions
 POS_DEAD       0
 POS_MORTALLYW	1
 POS_INCAP      2
 POS_STUNNED	3
 POS_SLEEPING	4
 POS_RESTING	5
 POS_SITTING	6
 POS_FIGHTING	7
 POS_STANDING	8	*/
  if (GET_POS(ch) < POS_SITTING && GET_POS(ch) != POS_RECLINING)
  {
    send_to_char(ch, "You are in no position to fight!!\r\n");
    return;
  }

  if (affected_by_spell(ch, PSIONIC_DEATH_URGE))
  {
    stop_fighting(ch);
    hit(ch, ch, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, FALSE);
    send_to_char(ch,
                 "\tDCrazed self-harm\tc overcomes you and you lash out against yourself!\tn  ");
    act("$n \tcis overcome with \tDcrazed self-harm and lashes out against $mself\tc!\tn", TRUE, ch,
        0, 0, TO_ROOM);
    return;
  }

  if (dementia_dust_action_lost(ch))
  { send_to_char(ch, "Your thoughts drift and you lose your action.\r\n"); return; }

  // confusion code
  // 20% chance to act normal
  if (AFF_FLAGGED(ch, AFF_CONFUSED) && rand_number(0, 4))
  {
    // 30% to do nothing
    if (rand_number(1, 100) <= 30)
    {
      send_to_char(ch, "\tDConfusion\tc overcomes you and you stand dumbfounded!\tn  ");
      act("$n \tcis overcome with \tDconfusion and stands dumbfounded\tc!\tn", TRUE, ch, 0, 0,
          TO_ROOM);
      stop_fighting(ch);
      USE_FULL_ROUND_ACTION(ch);
      return;
    } // 20% to flee
    else if (rand_number(1, 100) <= 20)
    {
      send_to_char(ch, "\tDFear\tc overcomes you!\tn  ");
      act("$n \tcis overcome with \tDfear\tc!\tn", TRUE, ch, 0, 0, TO_ROOM);
      perform_flee(ch);
      perform_flee(ch);
      return;
    } // 30% to attack random
    else
    {
      /* allocate memory for list */
      room_list = create_list();

      /* dummy check */
      if (!IN_ROOM(ch))
        return;

      /* build list */
      for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room)
        if (tch)
          add_to_list(tch, room_list);

      /* If our list is empty or has "0" entries, we free it from memory
       * and flee for the hills */
      if (room_list->iSize == 0)
      {
        free_list(room_list);
        return;
      }

      /* ok we should have something in the list, pick randomly and switch
         to our new target */
      tch = random_from_list(room_list);
      if (tch)
      {
        stop_fighting(ch);
        hit(ch, tch, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, FALSE);
        send_to_char(ch, "\tDConfusion\tc overcomes you and you lash out!\tn  ");
        act("$n \tcis overcome with \tDconfusion and lashes out\tc!\tn", TRUE, ch, 0, 0, TO_ROOM);
      }

      /* we're done, free the list */
      free_list(room_list);
      return;
    }
  }

  if (FIGHTING(ch) && AFF_FLAGGED(FIGHTING(ch), AFF_REPULSION) &&
      !is_using_ranged_weapon(ch, TRUE) && !IS_CASTING(ch) &&
      (!IS_NPC(ch) && !PRF_FLAGGED(ch, PRF_AUTOBLAST)) &&
      find_in_list(ch, FIGHTING(ch)->char_specials.repulse_blacklist) != NULL)
  {
    // We need to find a new target.
    room_list = create_list(); /* allocate memory for list */
    if (!IN_ROOM(ch))          /* dummy check */
      return;

    for (tch = world[IN_ROOM(ch)].people; tch; tch = tch->next_in_room) /* build list */
      if (tch && tch != ch && FIGHTING(ch) != tch && FIGHTING(tch) == ch)
        add_to_list(tch, room_list); // Add people who aren't this person, who are fighting us

    if (room_list->iSize == 0) // There's no one else to attack we aren't repulsed by
    {
      stop_fighting(ch);
      free_list(room_list);
      return;
    }
  }

  /* group members will autoassist if
   1)  npc or
   2)  pref flagged autoassist
   */
  if (GROUP(ch))
  {
    /* Beginner's Note: Reset simple_list iterator before use to prevent
     * cross-contamination from previous iterations. Without this reset,
     * if simple_list was used elsewhere and not completed, it would
     * continue from where it left off instead of starting fresh. */
    simple_list(NULL);

    while ((tch = (struct char_data *)simple_list(GROUP(ch)->members)) != NULL)
    {
      if (tch == ch)
        continue;
      if (!IS_NPC(tch) && !PRF_FLAGGED(tch, PRF_AUTOASSIST))
        continue;
      if (IN_ROOM(ch) != IN_ROOM(tch))
        continue;
      if (FIGHTING(tch))
        continue;
      if (GET_POS(tch) != POS_STANDING)
        continue;
      if (!CAN_SEE(tch, ch))
        continue;

      perform_assist(tch, ch);
    }
  }

  // your charmee, even if not grouped, should assist
  for (charmee = world[IN_ROOM(ch)].people; charmee; charmee = charmee->next_in_room)
    if (AFF_FLAGGED(charmee, AFF_CHARM) && charmee->master == ch && !FIGHTING(charmee) &&
        GET_POS(charmee) == POS_STANDING && CAN_SEE(charmee, ch))
      perform_assist(charmee, ch);

  /* here is our entry point for melee attack rotation */
  /* conditions for not performing melee attacks:
               -casting
               -total defense
               -grappling without light weapons*/
  if (phase == 1 && IS_NPC(ch))
  {
    MOB_COMBAT_SPELL_TURN(ch) = TRUE;
    performed_spell_turn = mob_try_combat_spell_turn(ch);
    MOB_COMBAT_SPELL_TURN(ch) = FALSE;
  }

  if (performed_spell_turn)
    ;
  else if (IS_CASTING(ch))
    ;
  else if (AFF_FLAGGED(ch, AFF_TOTAL_DEFENSE))
    send_to_char(ch, "You continue the battle in defensive positioning!\r\n");

  else if (AFF_FLAGGED(ch, AFF_GRAPPLED) &&
           (!is_using_light_weapon(ch, GET_EQ(ch, WEAR_WIELD_1)) ||
            !is_using_light_weapon(ch, GET_EQ(ch, WEAR_WIELD_OFFHAND)) ||
            GET_EQ(ch, WEAR_WIELD_2H)))
    send_to_char(ch, "You need to fight unarmed or with light weapons (both hands possible) while "
                     "grappling or being grappled! (options: remove weapon<s>, grapple <target>, "
                     "'freegrapple' to release or 'struggle' to try to escape)\r\n");

  else
  {
    /* handle smash defense */
    if (!IS_NPC(ch) && HAS_FEAT(ch, FEAT_SMASH_DEFENSE) && PRF_FLAGGED(ch, PRF_SMASH_DEFENSE) &&
        affected_by_spell(ch, SKILL_DEFENSIVE_STANCE) && !char_has_mud_event(ch, eSMASH_DEFENSE))
      handle_smash_defense(ch);

#define NORMAL_ATTACK_ROUTINE 0
    perform_attacks(ch, NORMAL_ATTACK_ROUTINE, phase);
#undef NORMAL_ATTACK_ROUTINE

    /* handle cleave - now includes Cleaving Strike perks */
    if (phase == 1 &&
        (HAS_FEAT(ch, FEAT_CLEAVE) || HAS_FEAT(ch, FEAT_GREAT_CLEAVE) ||
         has_perk(ch, PERK_FIGHTER_CLEAVING_STRIKE) || has_berserker_cleaving_strikes(ch) ||
         clan_enchant_wielded(ch, WEAPON_SPECAB_MIGHTY_CLEAVING)) &&
        !is_using_ranged_weapon(ch, TRUE))
      handle_cleave(ch);
  }
  /**/

  if (MOB_FLAGGED(ch, MOB_SPEC) && GET_MOB_SPEC(ch) && !MOB_FLAGGED(ch, MOB_NOTDEADYET) &&
      GET_HIT(ch) > 0)
  {
    char actbuf[MAX_INPUT_LENGTH] = "";
    (GET_MOB_SPEC(ch))(ch, ch, 0, actbuf);
  }

  // the mighty awesome fear code
  if (AFF_FLAGGED(ch, AFF_FEAR) && !rand_number(0, 2))
  {
    send_to_char(ch, "\tDFear\tc overcomes you!\tn  ");
    act("$n \tcis overcome with \tDfear\tc!\tn", TRUE, ch, 0, 0, TO_ROOM);
    perform_flee(ch);
  }
}

int get_monk_stunning_fist_dc(struct char_data *ch)
{
  int dc = 10;

  dc += (MONK_TYPE(ch) / 2);
  dc += GET_WIS_BONUS(ch);
  dc += get_monk_stunning_fist_dc_bonus(ch);
  dc += (HAS_FEAT(ch, FEAT_KEEN_STRIKE) * 4);

  return dc;
}

int dual_wielding_penalty(struct char_data *ch, bool offhand)
{
  int penalty = 0;
  struct obj_data *wielded = NULL;

  if (IS_NPC(ch) && ch->monster_multiweapon_mastery) return 0;

  if (offhand)
  {
    penalty = -10;
    wielded = GET_EQ(ch, WEAR_WIELD_OFFHAND);
    if (!wielded)
      return 0;
  }
  else
  {
    penalty = -6;
    wielded = GET_EQ(ch, WEAR_WIELD_1);
    if (!wielded)
      return 0;
  }

  if (is_using_light_weapon(ch, wielded) || HAS_FEAT(ch, FEAT_OVERSIZED_TWO_WEAPON_FIGHTING))
  {
    if (is_skilled_dualer(ch, 1))
    {
      penalty = -2;
    }
    else
    {
      if (offhand)
        penalty = -8;
      else
        penalty = -4;
    }
  }
  else if (is_skilled_dualer(ch, 1))
  {
    penalty = -4;
  }
  return penalty;
}

#undef HIT_MISS
#undef HIT_RESULT_ACTION
#undef HIT_NEED_RELOAD

#undef MODE_NORMAL_HIT      // Normal damage calculating in hit()
#undef MODE_DISPLAY_PRIMARY // Display damage info primary
#undef MODE_DISPLAY_OFFHAND // Display damage info offhand
#undef MODE_DISPLAY_RANGED  // Display damage info ranged

#undef MODE_2_WPN       /* two weapon fighting equivalent (reduce two weapon fighting penalty) */
#undef MODE_IMP_2_WPN   /* improved two weapon fighting - extra attack at -5 */
#undef MODE_GREAT_2_WPN /* greater two weapon fighting - extra attack at -10 */
#undef MODE_EPIC_2_WPN  /* perfect two weapon fighting - extra attack */

#undef THE_PRISONER       /* vnum for special mobile 'the prisoner' */
#undef DRACOLICH_PRISONER /* vnum for special mobile 'the dracolich of the prisoner' */
#undef CELESTIAL_LEVIATHAN

#undef DEBUGMODE

/* EoF */
