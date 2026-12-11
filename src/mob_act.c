/**************************************************************************
 *  File: mob_act.c                                   Part of LuminariMUD *
 *  Usage: Main mobile activity loop and coordination                     *
 *  Rewritten by Zusuk                                                    *
 *                                                                         *
 *  All rights reserved.  See license for complete information.           *
 *                                                                         *
 *  Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University *
 *  CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.              *
 **************************************************************************/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "comm.h"
#include "interpreter.h"
#include "handler.h"
#include "spells.h"
#include "constants.h"
#include "act.h"
#include "graph.h"
#include "fight.h"
#include "grapple.h"
#include "spec_procs.h"
#include "mud_event.h" /* for eSTUNNED */
#include "actions.h"
#include "legendary_techniques.h"
#include "modify.h"
#include "shop.h"
#include "quest.h"      /* so you can identify questmaster mobiles */
#include "dg_scripts.h" /* so you can identify script mobiles */
#include "evolutions.h"
#include "psionics.h"
#include "mob_act.h"
#include "mob_spellslots.h"
#include "mob_known_spells.h"
#include "mob_spells.h"

/* External function prototypes */
void npc_offensive_spells(struct char_data *ch);
void npc_racial_behave(struct char_data *ch);
bool mob_knows_assigned_spells(struct char_data *ch);

/* Charge only a selected enemy when the monster can close the gap in one action. */
bool mob_try_monster_charge(struct char_data *ch, struct char_data *vict)
{
  int distance, reach, speed;
  if (!ch || !vict || !IS_NPC(ch) || (!ch->monster_pounce && !ch->monster_powerful_charge_die) ||
      ch==vict || IN_ROOM(ch)==NOWHERE || IN_ROOM(ch)!=IN_ROOM(vict) ||
      ROOM_FLAGGED(IN_ROOM(ch),ROOM_PEACEFUL) || MOB_FLAGGED(ch,MOB_NO_AI) ||
      !AWAKE(ch) || IS_CASTING(ch) || GET_POS(ch)<=POS_SITTING ||
      AFF_FLAGGED(ch,AFF_STUN) || AFF_FLAGGED(ch,AFF_DAZED) || AFF_FLAGGED(ch,AFF_PARALYZED) ||
      AFF_FLAGGED(ch,AFF_NAUSEATED) || AFF_FLAGGED(ch,AFF_GRAPPLED) ||
      AFF_FLAGGED(ch,AFF_ENTANGLED) || AFF_FLAGGED(ch,AFF_CHARGING) || legendary_grounded(ch) ||
      char_has_mud_event(ch,eSTUNNED) || (FIGHTING(ch) && FIGHTING(ch)!=vict) ||
      !is_action_available(ch,atSTANDARD,FALSE) || !is_action_available(ch,atMOVE,FALSE)) return FALSE;
  distance=combat_distance(ch,vict);
  reach=combat_melee_range(ch,get_wielded(ch,ATTACK_TYPE_PRIMARY));
  speed=MAX(0,get_speed(ch,FALSE));
  if (distance<0 || (distance>reach && (!speed || distance-reach>2*speed))) return FALSE;
  if (FIGHTING(ch) && distance<=reach) return FALSE;
  perform_charge(ch,vict);
  return TRUE;
}

/* The game has no animal attitude ladder; empathy can end an animal's attack. */
bool mob_animal_empathy(struct char_data *ch, struct char_data *animal)
{
  static const char *forms[]={"", "wolf", "bear", "rat", "boar", "cat"};
  int form=ch->monster_senses[13];
  if (form<1 || form>5 || !animal || !IS_NPC(animal) || !IS_ANIMAL(animal) ||
      animal->master || !animal->player.name || !isname(forms[form],animal->player.name) ||
      IN_ROOM(ch)!=IN_ROOM(animal) || ch->char_specials.monster_empathy_ready>time(NULL) ||
      !is_action_available(ch,atSTANDARD,FALSE)) return FALSE;
  ch->char_specials.monster_empathy_ready=time(NULL)+60;
  USE_STANDARD_ACTION(ch);
  if (d20(ch)+GET_LEVEL(ch)+4 >= 15+GET_LEVEL(animal)) {
    act("$n calms $N with a soothing animal call.",FALSE,ch,NULL,animal,TO_NOTVICT);
    act("$n calms you with a soothing animal call.",FALSE,ch,NULL,animal,TO_VICT);
    if (FIGHTING(animal)==ch) stop_fighting(animal);
    if (FIGHTING(ch)==animal) stop_fighting(ch);
  } else act("$n attempts to calm $N with an animal call.",FALSE,ch,NULL,animal,TO_NOTVICT);
  return TRUE;
}

bool mob_try_monster_summon(struct char_data *ch)
{
  struct char_data *ally, *victim; int i; long source_id;
  if (!ch || !IS_NPC(ch) || ch->char_specials.monster_special_summoned || !(victim=FIGHTING(ch)) ||
      !ch->monster_summon.vnum || !ch->monster_summon.chance || !ch->monster_summon.count ||
      !ch->monster_summon.duration || ch->char_specials.monster_summon_ready>time(NULL) ||
      real_mobile(ch->monster_summon.vnum)==NOBODY || !is_action_available(ch,atSTANDARD,FALSE)) return FALSE;
  ch->char_specials.monster_summon_ready=time(NULL)+SECS_PER_REAL_DAY;
  USE_STANDARD_ACTION(ch);
  if (rand_number(1,100)>ch->monster_summon.chance) return TRUE;
  source_id=GET_ID(ch);
  for (i=0;i<ch->monster_summon.count;i++) {
    ally=read_mobile(ch->monster_summon.vnum,VIRTUAL); if (!ally) break;
    ally->char_specials.monster_special_summoned=TRUE;
    GET_EXP(ally)=0; GET_GOLD(ally)=0;
    char_to_room(ally,IN_ROOM(ch)); SET_BIT_AR(AFF_FLAGS(ally),AFF_CHARM); add_follower(ally,ch);
    attach_mud_event(new_mud_event(ePURGEMOB,ally,NULL),ch->monster_summon.duration*6*PASSES_PER_SEC);
    act("$n summons $N to aid in battle!",FALSE,ch,NULL,ally,TO_ROOM);
    if (find_char(source_id)!=ch || IN_ROOM(ch)==NOWHERE) break;
    if (IN_ROOM(victim)==IN_ROOM(ch)) set_fighting(ally,victim);
  }
  return TRUE;
}

void monster_update_freeze(struct char_data *ch)
{
  if (!ch || !IS_NPC(ch)) return;
  if (ch->monster_anatomy[7] && !FIGHTING(ch) && AWAKE(ch) && !AFF_FLAGGED(ch,AFF_HIDE)) {
    struct affected_type frozen; new_affect(&frozen); frozen.spell=AFFECT_MONSTER_FREEZE;
    frozen.duration=-1; SET_BIT_AR(frozen.bitvector,AFF_HIDE); affect_to_char(ch,&frozen);
  } else if ((!ch->monster_anatomy[7] || FIGHTING(ch) || !AWAKE(ch)) && affected_by_spell(ch,AFFECT_MONSTER_FREEZE))
    affect_from_char(ch,AFFECT_MONSTER_FREEZE);
}

void mobile_activity(void)
{
  struct char_data *ch = NULL, *next_ch = NULL, *vict = NULL, *tmp_char = NULL;
  struct obj_data *obj = NULL, *best_obj = NULL;
  int door = 0, found = FALSE, max = 0, where = -1;
  struct char_data *room_people = NULL; /* Cache for room occupants */
  SPECIAL_DECL(*spec_func);             /* Cache for spec proc function */
  int mob_rnum = 0;                     /* Cache for mob rnum */

  for (ch = character_list; ch; ch = next_ch)
  {
    next_ch = ch->next;

    /* Defensive check - verify character is still valid */
    if (!ch || ch->in_room == NOWHERE)
      continue;

    /* CRITICAL: Skip characters marked for extraction */
    if (MOB_FLAGGED(ch, MOB_NOTDEADYET))
      continue;

    if (IN_ROOM(ch) > top_of_world)
      continue;

    if (!IS_MOB(ch))
      continue;

    if (AFF_FLAGGED(ch,AFF_PETRIFIED)) continue;

    if (MOB_FLAGGED(ch, MOB_NO_AI))
      continue;

    /* Use the same round's decision for special procedures, AI and attacks. */
    if (dementia_dust_action_lost(ch))
      continue;

    if (AFF_FLAGGED(ch, AFF_STUN) || AFF_FLAGGED(ch, AFF_PARALYZED) || AFF_FLAGGED(ch, AFF_DAZED) ||
        char_has_mud_event(ch, eSTUNNED) || AFF_FLAGGED(ch, AFF_NAUSEATED))
    {
      send_to_char(ch, "You are unable to move!\r\n");
      continue;
    }

    /* Examine call for special procedure */
    /* not the AWAKE() type of checks are inside the spec_procs */
    if (MOB_FLAGGED(ch, MOB_SPEC) && !no_specials)
    {
      mob_rnum = GET_MOB_RNUM(ch); /* Cache the rnum lookup */
      spec_func = mob_index[mob_rnum].func;

      if (spec_func == NULL)
      {
        log("MOB ERROR: Mobile '%s' (vnum #%d) has the SPEC flag set but no special procedure "
            "assigned.",
            GET_NAME(ch), GET_MOB_VNUM(ch));
        log("MOB FIX: Either remove the SPEC flag from this mob in medit, OR assign a special "
            "procedure in the code (spec_assign.c).");
        log("MOB FIX: Common spec procs: shop_keeper, guild_guard, snake, cityguard, receptionist, "
            "cryogenicist, postmaster, bank.");
        log("MOB NOTE: The SPEC flag has been automatically removed to prevent further errors. Use "
            "'medit %d' and check 'mob flags'.",
            GET_MOB_VNUM(ch));
        REMOVE_BIT_AR(MOB_FLAGS(ch), MOB_SPEC);
      }
      else
      {
        char actbuf[MAX_INPUT_LENGTH] = "";
        if ((spec_func)(ch, ch, 0, actbuf))
          continue; /* go to next char */
      }
    }

    /* can't do any of the following if not at least AWAKE() and not casting */
    if (!AWAKE(ch) || IS_CASTING(ch))
      continue;

    monster_update_freeze(ch);
    monster_stench_round(ch); /* The aura remains active outside combat. */
    if (FIGHTING(ch))
    {
      if (monster_unnatural_aura_blocks(ch,FIGHTING(ch))) {
        struct char_data *source=FIGHTING(ch);
        stop_fighting(ch); if (FIGHTING(source)==ch) stop_fighting(source);
        continue;
      }
      monster_frightful_presence(ch);
      if (mob_try_monster_summon(ch)) continue;
      if (monster_jet_round(ch)) continue;
      if (mob_animal_empathy(ch,FIGHTING(ch))) continue;
      if (ch->monster_restriction[2].chance && GRAPPLE_TARGET(ch))
      {
        long source_id=GET_ID(ch);
        monster_swallow_attempt(ch,TRUE);
        if (find_char(source_id)!=ch || DEAD(ch) || IN_ROOM(ch)==NOWHERE || !FIGHTING(ch)) continue;
      }
      {
        long source_id=GET_ID(ch);
        monster_rake_attacks(ch,FALSE);
        if (find_char(source_id)!=ch || DEAD(ch) || IN_ROOM(ch)==NOWHERE || !FIGHTING(ch)) continue;
      }
      {
        int ability; long source_id=GET_ID(ch);
        for (ability=2; ability<=6; ability++) {
          bool used;
          if (ability==4) continue;
          used=monster_remaining_round(ch,ability);
          if (find_char(source_id)!=ch || used) break;
        }
        if (find_char(source_id)!=ch || ability<=6) continue;
      }
      if (mob_try_monster_charge(ch,FIGHTING(ch))) continue;
      {
        long source_id=GET_ID(ch); bool used;
        used=monster_rock_trample_round(ch,1);
        if (find_char(source_id)!=ch || used) continue;
        used=monster_rock_trample_round(ch,0);
        if (find_char(source_id)!=ch || used) continue;
      }
      if (monster_petrify_round(ch)) continue;
      if (!FIGHTING(ch)) continue;
      monster_gaze_round(ch);
      monster_fear_round(ch, 0); /* Aura is a free action. */
      if (monster_fear_round(ch, 1)) continue;
      if (monster_swallow_attempt(ch,FALSE)) continue;
      if (monster_engulf_round(ch)) continue;
    }

    /* A configured breath is an AI action, independent of normal hit procs. */
    if (FIGHTING(ch) && ch->monster_breath.type)
    {
      long source_id = GET_ID(ch);
      bool used_breath = monster_breath_round(ch);
      if (find_char(source_id) != ch) continue;
      if (DEAD(ch) || MOB_FLAGGED(ch, MOB_NOTDEADYET) || IN_ROOM(ch) == NOWHERE ||
          !FIGHTING(ch) || used_breath) continue;
    }

    /* Rake, constrict and swallow creatures can seek a hold during combat. */
    if (FIGHTING(ch) && (ch->monster_constrict_die > 0 || ch->monster_restriction[3].chance > 0 ||
                         ch->monster_rake_count > 0 || ch->monster_special[2].chance || ch->monster_special[3].chance) &&
        IN_ROOM(ch) == IN_ROOM(FIGHTING(ch)) && !GRAPPLE_ATTACKER(ch) &&
        (!GRAPPLE_TARGET(ch) || ch->monster_constrict_die > 0 || ch->monster_restriction[3].chance > 0 || ch->monster_special[2].chance || ch->monster_special[3].chance) &&
        combat_distance(ch, FIGHTING(ch)) <= combat_melee_range(ch, NULL) &&
        is_action_available(ch, atSTANDARD, FALSE) && rand_number(1, 4) == 1)
    {
      char argument[] = "";
      long source_id = GET_ID(ch);
      if (GRAPPLE_TARGET(ch)) do_pin(ch, argument, 0, 0);
      else do_grapple(ch, argument, 0, 0);
      if (find_char(source_id) != ch) continue;
      continue;
    }

    /* Regenerate spell slots for mobs using spell slot system */
    regenerate_mob_spell_slot(ch);

    /* Regenerate known spell slots for mobs */
    regenerate_known_spell_slot(ch);

    /* If the mob has no specproc, do the default actions */

    // entry point for npc race and class behaviour in combat -zusuk
    if (GET_LEVEL(ch) > NEWBIE_LEVEL && !MOB_FLAGGED(ch, MOB_NO_AI))
    {
      if (FIGHTING(ch))
      {
        if (dice(1, 4) == 1)
          npc_racial_behave(ch);
        else if (dice(1, 4) == 2)
          npc_ability_behave(ch);
        else if (dice(1, 4) == 3 && mob_knows_assigned_spells(ch))
          npc_assigned_spells(ch);
        else if (IS_NPC_CASTER(ch) || mob_has_known_spells(ch))
        {
          /* Use specialized wizard AI for wizard and sorcerer mobs */
          if (GET_CLASS(ch) == CLASS_WIZARD || GET_CLASS(ch) == CLASS_SORCERER)
            wizard_combat_ai(ch);
          else
            npc_offensive_spells(ch);
        }
        else
          npc_class_behave(ch);
        continue;
      }
      else if (!rand_number(0, 15) && (IS_NPC_CASTER(ch) || mob_has_known_spells(ch)))
      {
        /* not in combat - reduced from 12.5% to 6.25% chance */
        /* Wizards and sorcerers use specialized pre-buffing with long-duration spells */
        if (GET_CLASS(ch) == CLASS_WIZARD || GET_CLASS(ch) == CLASS_SORCERER)
          wizard_cast_prebuff(ch);
        else
          npc_spellup(ch);
      }
      else if (!rand_number(0, 15) && IS_PSIONIC(ch))
      {
        /* not in combat - reduced from 12.5% to 6.25% chance */
        npc_psionic_powerup(ch);
      }
      else if (!rand_number(0, 8) && !IS_NPC_CASTER(ch))
      {
        /* not in combat, non-caster */
        ; // this is where we'd put mob AI to use hide skill, etc
      }
    }

    /* send out mobile echos to room or zone */
    mobile_echos(ch);

    /* Scavenger (picking up objects) */
    if (MOB_FLAGGED(ch, MOB_SCAVENGER) && !rand_number(0, 10))
    {
      struct obj_data *room_objs = world[IN_ROOM(ch)].contents;
      if (room_objs) /* Only proceed if there are objects */
      {
        max = 1;
        best_obj = NULL;
        for (obj = room_objs; obj; obj = obj->next_content)
          if (CAN_GET_OBJ(ch, obj) && GET_OBJ_COST(obj) > max)
          {
            best_obj = obj;
            max = GET_OBJ_COST(obj);
          }
        if (best_obj != NULL)
        {
          obj_from_room(best_obj);
          obj_to_char(best_obj, ch);
          act("$n gets $p.", FALSE, ch, best_obj, 0, TO_ROOM);

          if ((where = find_eq_pos(ch, best_obj, 0)) > 0)
            perform_wear(ch, best_obj, where);

          continue;
        }
      }
    }

    /* Aggressive Mobs */
    if (!MOB_FLAGGED(ch, MOB_HELPER) && ch->char_specials.monster_resurrection_avoid_until<=time(NULL) &&
        (!AFF_FLAGGED(ch, AFF_BLIND) || !AFF_FLAGGED(ch, AFF_CHARM)))
    {
      found = FALSE;
      room_people = world[IN_ROOM(ch)].people; /* Cache room people list */
      int room_is_singlefile =
          ROOM_FLAGGED(IN_ROOM(ch), ROOM_SINGLEFILE); /* Cache specific room flag */
      int mob_is_wimpy = MOB_FLAGGED(ch, MOB_WIMPY);
      int mob_is_encounter = MOB_FLAGGED(ch, MOB_ENCOUNTER);
      int mob_level = GET_LEVEL(ch);

      for (vict = room_people; vict && !found; vict = vict->next_in_room)
      {
        int can_see_vict; /* Cache visibility check */

        if (IS_NPC(vict) && !IS_PET(vict))
          continue;

        if (IS_PET(vict) && IS_NPC(vict->master))
          continue;

        if (monster_unnatural_aura_blocks(ch,vict)) continue;
        can_see_vict = CAN_SEE(ch, vict) || can_blindsense_creature(ch, vict); /* Cache this expensive check */
        if (!can_see_vict || (!IS_NPC(vict) && PRF_FLAGGED(vict, PRF_NOHASSLE)))
          continue;

        if (mob_is_wimpy && AWAKE(vict))
          continue;

        if (room_is_singlefile && (ch->next_in_room != vict && vict->next_in_room != ch))
          continue;

        if (MOB_FLAGGED(ch, MOB_AGGRESSIVE) || (MOB_FLAGGED(ch, MOB_AGGR_EVIL) && IS_EVIL(vict)) ||
            (MOB_FLAGGED(ch, MOB_AGGR_NEUTRAL) && IS_NEUTRAL(vict)) ||
            (MOB_FLAGGED(ch, MOB_AGGR_GOOD) && IS_GOOD(vict)))
        {
          if (IS_ANIMAL(ch) && HAS_FEAT(vict, FEAT_SOUL_OF_THE_FEY))
          {
            continue;
          }
          if (IS_UNDEAD(ch) && HAS_FEAT(vict, FEAT_ONE_OF_US))
          {
            continue;
          }
          if (HAS_FEAT(ch, FEAT_COWARDLY) && dice(1, 4) < 4)
            continue;
          if (mob_is_encounter && ((mob_level - GET_LEVEL(vict)) < 2))
          {
            // We don't want abandoned random encounters killing people they weren't meant for
            if (!mob_try_monster_charge(ch,vict))
              hit(ch, vict, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, FALSE);
            found = TRUE;
            /* CRITICAL: mob may have been extracted during combat */
            if (!ch || ch->in_room == NOWHERE)
              break;
          }
          else if (!mob_is_encounter)
          {
            // all other aggro mobs
            if (!mob_try_monster_charge(ch,vict))
              hit(ch, vict, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, FALSE);
            found = TRUE;
            /* CRITICAL: mob may have been extracted during combat */
            if (!ch || ch->in_room == NOWHERE)
              break;
          }
        }
      }
    }

    /* Mob Memory */
    found = FALSE;
    /* loop through room, check if each person is in memory */
    room_people = world[IN_ROOM(ch)].people; /* Re-use cached list if still valid */
    for (vict = room_people; vict && !found; vict = vict->next_in_room)
    {
      /* this function cross-references memory-list with vict */
      if (!is_in_memory(ch, vict))
        continue;

      /* bingo! */
      found = TRUE;
      if (!FIGHTING(ch))
      {
        act("'!!', exclaims $n.", FALSE, ch, 0, 0, TO_ROOM);
        if (!mob_try_monster_charge(ch,vict))
          hit(ch, vict, TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, FALSE);
        /* CRITICAL: mob may have been extracted during combat */
        if (!ch || ch->in_room == NOWHERE)
          continue;
      }
    }

    /* NOTE old charmee rebellion - Deprecated by current system
     * use to be here */

    /* Helper Mobs */
    if ((MOB_FLAGGED(ch, MOB_HELPER) || MOB_FLAGGED(ch, MOB_GUARD)) &&
        (!AFF_FLAGGED(ch, AFF_BLIND) || !AFF_FLAGGED(ch, AFF_CHARM)))
    {
      found = FALSE;
      room_people = world[IN_ROOM(ch)].people; /* Re-use cached list */
      int mob_is_guard = MOB_FLAGGED(ch, MOB_GUARD);
      int mob_is_helper = MOB_FLAGGED(ch, MOB_HELPER);

      for (vict = room_people; vict && !found; vict = vict->next_in_room)
      {
        if (ch == vict || !IS_NPC(vict) || !FIGHTING(vict))
          continue;
        /* Skip if both are in the same group AND at least one is a pet */
        if (GROUP(vict) && GROUP(vict) == GROUP(ch) && (IS_PET(ch) || IS_PET(vict)))
          continue;
        /* Skip group/follower assistance if neither has MOB_MOB_ASSIST flag */
        if ((GROUP(vict) && GROUP(vict) == GROUP(ch)) || (ch->master == vict || vict->master == ch))
        {
          if (!MOB_FLAGGED(ch, MOB_MOB_ASSIST) && !MOB_FLAGGED(vict, MOB_MOB_ASSIST))
            continue;
        }
        /* Skip if in master/follower relationship AND at least one is a pet */
        if ((ch->master == vict || vict->master == ch) && (IS_PET(ch) || IS_PET(vict)))
          continue;
        if (IS_NPC(FIGHTING(vict)) || ch == FIGHTING(vict))
          continue;
        if (mob_is_guard && !mob_is_helper && !MOB_FLAGGED(vict, MOB_CITIZEN))
          continue;
        if (mob_is_guard && (mob_is_helper || MOB_FLAGGED(vict, MOB_CITIZEN)))
          if (ch->mission_owner && vict->mission_owner && ch->mission_owner != vict->mission_owner)
            continue;
        if (mob_is_helper && IS_ANIMAL(vict))
          continue;

        act("$n jumps to the aid of $N!", FALSE, ch, 0, vict, TO_ROOM);
        if (!mob_try_monster_charge(ch,FIGHTING(vict)))
          hit(ch, FIGHTING(vict), TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, FALSE);
        found = TRUE;
        /* CRITICAL: mob may have been extracted during combat */
        if (!ch || ch->in_room == NOWHERE)
          break;
      }
      if (found)
        continue;
    }

    /* Mob-to-Mob Assistance (for grouped/following mobs with MOB_MOB_ASSIST flag) */
    if (MOB_FLAGGED(ch, MOB_MOB_ASSIST) &&
        (!AFF_FLAGGED(ch, AFF_BLIND) && !AFF_FLAGGED(ch, AFF_CHARM)))
    {
      found = FALSE;
      room_people = world[IN_ROOM(ch)].people; /* Re-use cached list */

      for (vict = room_people; vict && !found; vict = vict->next_in_room)
      {
        if (ch == vict || !IS_NPC(vict) || !FIGHTING(vict))
          continue;
        /* Only assist if in group or follower relationship */
        if (!((GROUP(vict) && GROUP(vict) == GROUP(ch)) ||
              (ch->master == vict || vict->master == ch)))
          continue;
        /* Skip if either is a pet */
        if (IS_PET(ch) || IS_PET(vict))
          continue;
        /* Skip if attacking another NPC or attacking us */
        if (IS_NPC(FIGHTING(vict)) || ch == FIGHTING(vict))
          continue;
        /* Must have MOB_MOB_ASSIST flag */
        if (!MOB_FLAGGED(vict, MOB_MOB_ASSIST))
          continue;

        act("$n jumps to the aid of $N!", FALSE, ch, 0, vict, TO_ROOM);
        if (!mob_try_monster_charge(ch,FIGHTING(vict)))
          hit(ch, FIGHTING(vict), TYPE_UNDEFINED, DAM_RESERVED_DBC, 0, FALSE);
        found = TRUE;
        /* CRITICAL: mob may have been extracted during combat */
        if (!ch || ch->in_room == NOWHERE)
          break;
      }
      if (found)
        continue;
    }

    /* Mob Movement */

    /* follow set path for mobile (like patrols) */
    if (move_on_path(ch))
      continue;

    /* hunt a victim, if applicable */
    if (MOB_FLAGGED(ch, MOB_HUNTER))
      hunt_victim(ch);

    /* (mob-listen) is mob interested in fights nearby*/
    if (MOB_FLAGGED(ch, MOB_LISTEN) && !ch->master)
    {
      for (door = 0; door < DIR_COUNT; door++)
      {
        if (!CAN_GO(ch, door))
          continue;
        for (vict = world[EXIT(ch, door)->to_room].people; vict; vict = vict->next_in_room)
        {
          if (FIGHTING(vict) && !rand_number(0, 3) && !ROOM_FLAGGED(vict->in_room, ROOM_NOTRACK))
          {
            perform_move(ch, door, 1);
            /* CRITICAL: mob may have been extracted during move */
            if (!ch || ch->in_room == NOWHERE)
              return;
            continue;
          }
        }
      }
    }

    /* random movement */
    if (!rand_number(0, 2)) // customize frequency
      if (!affected_by_spell(ch,AFFECT_MONSTER_FREEZE) && !MOB_FLAGGED(ch, MOB_SENTINEL) && (GET_POS(ch) == POS_STANDING) &&
          ((door = rand_number(0, 18)) < DIR_COUNT) && CAN_GO(ch, door) &&
          !ROOM_FLAGGED(EXIT(ch, door)->to_room, ROOM_NOMOB) &&
          !ROOM_FLAGGED(EXIT(ch, door)->to_room, ROOM_DEATH) &&
          (!MOB_FLAGGED(ch, MOB_STAY_ZONE) ||
           (world[EXIT(ch, door)->to_room].zone == world[IN_ROOM(ch)].zone)))
      {
        /* If the mob is charmed, do not move the mob. */
        if (ch->master == NULL)
        {
          perform_move(ch, door, 1);
          /* CRITICAL: mob may have been extracted during move */
          if (!ch || ch->in_room == NOWHERE)
            continue;
        }
      }

    /* helping group members use to be here, now its in
     * perform_violence() in fight.c */

    /* a function to move mobile back to its loadroom (if sentinel) */
    /*    if (!HUNTING(ch) && !MEMORY(ch) && !ch->master &&
            MOB_FLAGGED(ch, MOB_SENTINEL) && !IS_PET(ch) &&
            GET_MOB_LOADROOM(ch) != IN_ROOM(ch))
      hunt_loadroom(ch);
*/
    // /* pets return to their master */
    // if (GET_POS(ch) == POS_STANDING && IS_PET(ch) && IN_ROOM(ch->master) != IN_ROOM(ch) && !HUNTING(ch))
    // {
    //   HUNTING(ch) = ch->master;
    //   hunt_victim(ch);
    // }

    /* return mobile to preferred (default) position if necessary */
    if (GET_POS(ch) != GET_DEFAULT_POS(ch) && MOB_FLAGGED(ch, MOB_SENTINEL) &&
        GET_MOB_LOADROOM(ch) == IN_ROOM(ch))
    {
      if (GET_DEFAULT_POS(ch) == POS_SITTING)
      {
        do_sit(ch, NULL, 0, 0);
      }
      else if (GET_DEFAULT_POS(ch) == POS_RECLINING)
      {
        do_recline(ch, NULL, 0, 0);
      }
      else if (GET_DEFAULT_POS(ch) == POS_RESTING)
      {
        do_rest(ch, NULL, 0, 0);
      }
      else if (GET_DEFAULT_POS(ch) == POS_STANDING)
      {
        do_stand(ch, NULL, 0, 0);
      }
      else if (GET_DEFAULT_POS(ch) == POS_SLEEPING)
      {
        int go_to_sleep = FALSE;
        do_rest(ch, NULL, 0, 0);

        // only go back to sleep if no PCs in the room, and percentage
        if (rand_number(1, 100) <= 10)
        {
          go_to_sleep = TRUE;
          for (tmp_char = world[ch->in_room].people; tmp_char; tmp_char = tmp_char->next_in_room)
          {
            if (!IS_NPC(tmp_char) && CAN_SEE(ch, tmp_char))
            {
              // don't go to sleep
              go_to_sleep = FALSE;
              break;
            }
          }
        }

        if (go_to_sleep == TRUE)
          do_sleep(ch, NULL, 0, 0);
      }
    }

    /* Add new mobile actions here */

  } /* end for() */
}
