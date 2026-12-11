/**************************************************************************
 *  File: medit.c                                      Part of LuminariMUD *
 *  Usage: Oasis OLC - Mobiles.                                            *
 *                                                                         *
 * Copyright 1996 Harvey Gilpin. 1997-2001 George Greer.                   *
 **************************************************************************/

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "deities.h"
#include "religion.h"
#include "utils.h"
#include "interpreter.h"
#include "comm.h"
#include "spells.h"
#include "db.h"
#include "shop.h"
#include "genolc.h"
#include "genmob.h"
#include "genzon.h"
#include "genshp.h"
#include "oasis.h"
#include "handler.h"
#include "constants.h"
#include "improved-edit.h"
#include "dg_olc.h"
#include "screen.h"
#include "fight.h"
#include "race.h"
#include "class.h"
#include "feats.h"
#include "modify.h" /* for smash_tilde */
#include "spec_procs.h"
#include "monster_presets.h"

/* local functions */
static void init_mobile(struct char_data *mob);
static void medit_save_to_disk(zone_vnum zone_num);
static void medit_disp_positions(struct descriptor_data *d);
static void medit_disp_sex(struct descriptor_data *d);
static void medit_disp_race(struct descriptor_data *d);
static void medit_disp_subrace1(struct descriptor_data *d);
static void medit_disp_subrace2(struct descriptor_data *d);
static void medit_disp_subrace3(struct descriptor_data *d);
static void medit_disp_class(struct descriptor_data *d);
static void medit_disp_size(struct descriptor_data *d);
static void medit_disp_attack_types(struct descriptor_data *d);
static bool medit_illegal_mob_flag(int fl);
static int medit_get_mob_flag_by_number(int num);
static void medit_disp_mob_flags(struct descriptor_data *d);
static void medit_disp_aff_flags(struct descriptor_data *d);
static void medit_disp_menu(struct descriptor_data *d);

void medit_add_class_feats(struct descriptor_data *d)
{
  int cl = 0, lvl = 0;
  struct char_data *mob = OLC_MOB(d);
  struct class_feat_assign *feat_assign = NULL;

  if (!mob)
    return;

  if (class_list[cl].featassign_list == NULL)
    return;

  cl = GET_CLASS(mob);

  for (lvl = 1; lvl <= GET_LEVEL(mob); lvl++)
  {
    for (feat_assign = class_list[cl].featassign_list; feat_assign != NULL;
         feat_assign = feat_assign->next)
    {
      if (feat_assign->level_received == lvl)
      {
        MOB_SET_FEAT(mob, feat_assign->feat_num, MOB_HAS_FEAT(mob, feat_assign->feat_num) + 1);
      }
    }
  }
}

void medit_clear_all_feats(struct descriptor_data *d)
{
  struct char_data *mob = OLC_MOB(d);
  int i = 0;

  if (!mob)
    return;

  for (i = 0; i < FEAT_LAST_FEAT; i++)
  {
    MOB_SET_FEAT(mob, i, 0);
  }
}

void medit_clear_all_spells(struct descriptor_data *d)
{
  struct char_data *mob = OLC_MOB(d);
  int i = 0;

  if (!mob)
    return;

  for (i = 1; i < NUM_SPELLS; i++)
  {
    MOB_KNOWS_SPELL(mob, i) = 0;
  }
}

bool does_mob_have_feats(struct char_data *mob)
{
  if (!mob)
    return false;
  if (!IS_NPC(mob))
    return false;

  int i = 0;
  for (i = 0; i < FEAT_LAST_FEAT; i++)
    if (MOB_HAS_FEAT(mob, i))
      return true;

  return false;
}

bool does_mob_have_spells(struct char_data *mob)
{
  if (!mob)
    return false;
  if (!IS_NPC(mob))
    return false;

  int i = 0;
  for (i = 1; i < NUM_SPELLS; i++)
    if (MOB_KNOWS_SPELL(mob, i) > 0)
      return true;
  return false;
}


void medit_disp_add_feats(struct descriptor_data *d)
{
  int i = 0, count = 0;

  write_to_output(d, "\r\nKnown Feats\r\n");

  for (i = 0; i < FEAT_LAST_FEAT; i++)
  {
    if (MOB_HAS_FEAT(OLC_MOB(d), i))
    {
      if (count > 0)
        write_to_output(d, ", ");
      write_to_output(d, "%s", feat_list[i].name);
      if (feat_list[i].can_stack)
        write_to_output(d, "(x%d)", MOB_HAS_FEAT(OLC_MOB(d), i));
      count++;
    }
  }
  write_to_output(
      d, "\r\n\r\nType addclassfeats to add all class feats for any classes the mob has.\r\n");
  write_to_output(d, "Enter erase to delete all feats, or quit to exit this screen.\r\n");
  write_to_output(d, "\r\nPlease enter the name of the feat you wish to toggle: ");
}

void medit_disp_add_spells(struct descriptor_data *d)
{
  int i = 0, count = 0;

  write_to_output(d, "\r\nKnown Spells\r\n");

  for (i = 1; i < NUM_SPELLS; i++)
  {
    if (MOB_KNOWS_SPELL(OLC_MOB(d), i))
    {
      if (count > 0)
        write_to_output(d, ", ");
      write_to_output(d, "%s", spell_info[i].name);
      count++;
    }
  }
  write_to_output(d, "\r\n\r\nEnter erase to delete all spells, or quit to exit this screen.\r\n");
  write_to_output(d, "Please understand that these spells are in addition to any the mob might "
                     "know from having spellcaster class levels.\r\n");
  write_to_output(d, "\r\nPlease enter the name of the spell you wish to toggle: ");
}


/*  utility functions */
ACMD(do_oasis_medit)
{
  int number = NOBODY, save = 0, real_num;
  struct descriptor_data *d;
  char buf1[MAX_STRING_LENGTH] = {'\0'};
  char buf2[MAX_STRING_LENGTH] = {'\0'};

  /* No building as a mob or while being forced. */
  if (IS_NPC(ch) || !ch->desc || STATE(ch->desc) != CON_PLAYING)
    return;

  /* Parse any arguments */
  two_arguments(argument, buf1, sizeof(buf1), buf2, sizeof(buf2));

  if (!*buf1)
  {
    send_to_char(ch, "Specify a mobile VNUM to edit.\r\n");
    return;
  }
  else if (!isdigit(*buf1))
  {
    if (str_cmp("save", buf1) != 0)
    {
      send_to_char(ch, "Yikes!  Stop that, someone will get hurt!\r\n");
      return;
    }

    save = TRUE;

    if (is_number(buf2))
      number = atoi(buf2);
    else if (GET_OLC_ZONE(ch) > 0)
    {
      zone_rnum zlok;

      if ((zlok = real_zone(GET_OLC_ZONE(ch))) == NOWHERE)
        number = NOWHERE;
      else
        number = genolc_zone_bottom(zlok);
    }

    if (number == NOWHERE)
    {
      send_to_char(ch, "Save which zone?\r\n");
      return;
    }
  }

  /* If a numeric argument was given (like a room number), get it. */
  if (number == NOBODY)
    number = atoi(buf1);

  /* Check that whatever it is isn't already being edited. */
  for (d = descriptor_list; d; d = d->next)
  {
    if (STATE(d) == CON_MEDIT)
    {
      if (d->olc && OLC_NUM(d) == number)
      {
        send_to_char(ch, "That mobile is currently being edited by %s.\r\n",
                     GET_NAME(d->character));
        return;
      }
    }
  }

  d = ch->desc;

  /* Give descriptor an OLC structure. */
  if (d->olc)
  {
    mudlog(BRF, LVL_IMMORT, TRUE, "SYSERR: do_oasis_medit: Player already had olc structure.");
    free(d->olc);
  }

  CREATE(d->olc, struct oasis_olc_data, 1);

  /* Find the zone. */
  OLC_ZNUM(d) = save ? real_zone(number) : real_zone_by_thing(number);
  if (OLC_ZNUM(d) == NOWHERE)
  {
    send_to_char(ch, "Sorry, there is no zone for that number!\r\n");
    free(d->olc);
    d->olc = NULL;
    return;
  }

  /* Everyone but IMPLs can only edit zones they have been assigned. */
  if (!can_edit_zone(ch, OLC_ZNUM(d)))
  {
    send_cannot_edit(ch, zone_table[OLC_ZNUM(d)].number);
    /* Free the OLC structure. */
    free(d->olc);
    d->olc = NULL;
    return;
  }

  /* If save is TRUE, save the mobiles. */
  if (save)
  {
    send_to_char(ch, "Saving all mobiles in zone %d.\r\n", zone_table[OLC_ZNUM(d)].number);
    mudlog(CMP, MAX(LVL_BUILDER, GET_INVIS_LEV(ch)), TRUE, "OLC: %s saves mobile info for zone %d.",
           GET_NAME(ch), zone_table[OLC_ZNUM(d)].number);

    /* Save the mobiles. */
    save_mobiles(OLC_ZNUM(d));

    /* Free the olc structure stored in the descriptor. */
    free(d->olc);
    d->olc = NULL;
    return;
  }

  OLC_NUM(d) = number;

  /* If this is a new mobile, setup a new one, otherwise, setup the
     existing mobile. */
  if ((real_num = real_mobile(number)) == NOBODY)
    medit_setup_new(d);
  else
    medit_setup_existing(d, real_num, QMODE_NONE);

  medit_disp_menu(d);
  STATE(d) = CON_MEDIT;

  /* Display the OLC messages to the players in the same room as the
     builder and also log it. */
  act("$n starts using OLC.", TRUE, d->character, 0, 0, TO_ROOM);
  SET_BIT_AR(PLR_FLAGS(ch), PLR_WRITING);

  mudlog(CMP, LVL_IMMORT, TRUE, "OLC: %s starts editing zone %d allowed zone %d", GET_NAME(ch),
         zone_table[OLC_ZNUM(d)].number, GET_OLC_ZONE(ch));
}

static void medit_save_to_disk(zone_vnum foo)
{
  save_mobiles(real_zone(foo));
}

void medit_setup_new(struct descriptor_data *d)
{
  struct char_data *mob;

  /* Allocate a scratch mobile structure. */
  CREATE(mob, struct char_data, 1);

  init_mobile(mob);

  GET_MOB_RNUM(mob) = NOBODY;
  /* Set up some default strings. */
  GET_ALIAS(mob) = strdup("mob unfinished");
  GET_SDESC(mob) = strdup("the unfinished mob");
  GET_LDESC(mob) = strdup("An unfinished mob stands here.\r\n");
  GET_DDESC(mob) = strdup("It looks unfinished.\r\n");
  /* these don't need to be set up with defaults, because if we
   * don't assign a value, they will use the stock messages*/
  GET_WALKIN(mob) = strdup("$n enters from");
  GET_WALKOUT(mob) = strdup("$n leaves");

  SCRIPT(mob) = NULL;
  mob->proto_script = OLC_SCRIPT(d) = NULL;

  OLC_MOB(d) = mob;
  /* Has changed flag. (It hasn't so far, we just made it.) */
  OLC_VAL(d) = FALSE;
  OLC_ITEM_TYPE(d) = MOB_TRIGGER;
}

void medit_setup_existing(struct descriptor_data *d, int rmob_num, int mode)
{
  struct char_data *mob;

  /* Allocate a scratch mobile structure. */
  CREATE(mob, struct char_data, 1);

  copy_mobile(mob, mob_proto + rmob_num);

  OLC_MOB(d) = mob;
  OLC_ITEM_TYPE(d) = MOB_TRIGGER;
  dg_olc_script_copy(d);
  /*
   * The edited mob must not have a script.
   * It will be assigned to the updated mob later, after editing.
   */
  SCRIPT(mob) = NULL;
  OLC_MOB(d)->proto_script = NULL;
  /* Initialize current spec proc selection from prototype index */
  if (rmob_num != NOBODY)
    OLC(d)->specmob = mob_index[rmob_num].func;
}

/* Ideally, this function should be in db.c, but I'll put it here for portability. */
static void init_mobile(struct char_data *mob)
{
  clear_char(mob);

  GET_HIT(mob) = GET_PSP(mob) = 1;
  GET_MAX_PSP(mob) = GET_MAX_MOVE(mob) = 100;
  GET_NDD(mob) = GET_SDD(mob) = 1;
  GET_WEIGHT(mob) = 200;
  GET_HEIGHT(mob) = 200;

  GET_REAL_STR(mob) = 10;
  GET_REAL_CON(mob) = 10;
  GET_REAL_DEX(mob) = 10;
  GET_REAL_INT(mob) = 10;
  GET_REAL_WIS(mob) = 10;
  GET_REAL_CHA(mob) = 10;
  mob->aff_abils = mob->real_abils;
  reset_char_points(mob);

  SET_BIT_AR(MOB_FLAGS(mob), MOB_ISNPC);
  mob->player_specials = &dummy_mob;
}

/* Save new/edited mob to memory. */
void medit_save_internally(struct descriptor_data *d)
{
  int i;
  mob_rnum new_rnum;
  struct descriptor_data *dsc;
  struct char_data *mob;

  i = (real_mobile(OLC_NUM(d)) == NOBODY);

  if ((new_rnum = add_mobile(OLC_MOB(d), OLC_NUM(d))) == NOBODY)
  {
    log("medit_save_internally: add_mobile failed.");
    return;
  }

  /* Apply selected spec proc to prototype index */
  mob_index[new_rnum].func = OLC(d)->specmob;

  /* Update triggers and free old proto list */
  if (mob_proto[new_rnum].proto_script && mob_proto[new_rnum].proto_script != OLC_SCRIPT(d))
    free_proto_script(&mob_proto[new_rnum], MOB_TRIGGER);

  mob_proto[new_rnum].proto_script = OLC_SCRIPT(d);

  /* this takes care of the mobs currently in-game */
  for (mob = character_list; mob; mob = mob->next)
  {
    if (GET_MOB_RNUM(mob) != new_rnum)
      continue;

    /* remove any old scripts */
    if (SCRIPT(mob))
      extract_script(mob, MOB_TRIGGER);

    free_proto_script(mob, MOB_TRIGGER);
    copy_proto_script(&mob_proto[new_rnum], mob, MOB_TRIGGER);
    assign_triggers(mob, MOB_TRIGGER);
  }
  /* end trigger update */

  if (!i) /* Only renumber on new mobiles. */
    return;

  /* Update keepers in shops being edited and other mobs being edited. */
  for (dsc = descriptor_list; dsc; dsc = dsc->next)
  {
    if (STATE(dsc) == CON_SEDIT)
      S_KEEPER(OLC_SHOP(dsc)) +=
          (S_KEEPER(OLC_SHOP(dsc)) != NOTHING && S_KEEPER(OLC_SHOP(dsc)) >= new_rnum);
    else if (STATE(dsc) == CON_MEDIT)
      GET_MOB_RNUM(OLC_MOB(dsc)) +=
          (GET_MOB_RNUM(OLC_MOB(dsc)) != NOTHING && GET_MOB_RNUM(OLC_MOB(dsc)) >= new_rnum);
    else if (STATE(dsc) == CON_HLQEDIT)
      GET_MOB_RNUM(OLC_MOB(dsc)) +=
          (GET_MOB_RNUM(OLC_MOB(dsc)) != NOTHING && GET_MOB_RNUM(OLC_MOB(dsc)) >= new_rnum);
  }

  /* Update other people in zedit too. From: C.Raehl 4/27/99 */
  for (dsc = descriptor_list; dsc; dsc = dsc->next)
    if (STATE(dsc) == CON_ZEDIT)
      for (i = 0; OLC_ZONE(dsc)->cmd[i].command != 'S'; i++)
        if (OLC_ZONE(dsc)->cmd[i].command == 'M')
          if (OLC_ZONE(dsc)->cmd[i].arg1 >= new_rnum)
            OLC_ZONE(dsc)->cmd[i].arg1++;
}

/* Menu functions
   Display positions. (sitting, standing, etc) */
static void medit_disp_positions(struct descriptor_data *d)
{
  get_char_colors(d->character);
  clear_screen(d);
  column_list(d->character, 0, position_types, NUM_POSITIONS, TRUE);
  write_to_output(d, "Enter position number : ");
}

/* Display the gender of the mobile. */
static void medit_disp_sex(struct descriptor_data *d)
{
  get_char_colors(d->character);
  clear_screen(d);
  column_list(d->character, 0, genders, NUM_GENDERS, TRUE);
  write_to_output(d, "Enter gender number : ");
}

void medit_disp_race(struct descriptor_data *d)
{
  int counter, columns = 0;

  get_char_colors(d->character);
  clear_screen(d);

  for (counter = 0; counter < NUM_RACE_TYPES; counter++)
  {
    write_to_output(d, "%s%2d%s) %s%-20.20s %s", grn, counter, nrm, yel, race_family_types[counter],
                    !(++columns % 3) ? "\r\n" : "");
  }
  write_to_output(d, "\r\n%s(You can choose 99 for random)", nrm);
  write_to_output(d, "\r\n%sEnter race number : ", nrm);
}

void medit_disp_subrace1(struct descriptor_data *d)
{
  int counter, columns = 0;

  get_char_colors(d->character);
  clear_screen(d);

  for (counter = 0; counter < NUM_SUB_RACES; counter++)
  {
    write_to_output(d, "%s%2d%s) %s%-20.20s %s", grn, counter, nrm, yel, npc_subrace_types[counter],
                    !(++columns % 3) ? "\r\n" : "");
  }
  write_to_output(d, "\r\n%s(You can choose 99 for random)", nrm);
  write_to_output(d, "\r\n%sEnter subrace number : ", nrm);
}

void medit_disp_subrace2(struct descriptor_data *d)
{
  int counter, columns = 0;

  get_char_colors(d->character);
  clear_screen(d);

  for (counter = 0; counter < NUM_SUB_RACES; counter++)
  {
    write_to_output(d, "%s%2d%s) %s%-20.20s %s", grn, counter, nrm, yel, npc_subrace_types[counter],
                    !(++columns % 3) ? "\r\n" : "");
  }
  write_to_output(d, "\r\n%s(You can choose 99 for random)", nrm);
  write_to_output(d, "\r\n%sEnter subrace number : ", nrm);
}

void medit_disp_subrace3(struct descriptor_data *d)
{
  int counter, columns = 0;

  get_char_colors(d->character);
  clear_screen(d);

  for (counter = 0; counter < NUM_SUB_RACES; counter++)
  {
    write_to_output(d, "%s%2d%s) %s%-20.20s %s", grn, counter, nrm, yel, npc_subrace_types[counter],
                    !(++columns % 3) ? "\r\n" : "");
  }
  write_to_output(d, "\r\n%s(You can choose 99 for random)", nrm);
  write_to_output(d, "\r\n%sEnter subrace number : ", nrm);
}

void medit_disp_class(struct descriptor_data *d)
{
  int counter, columns = 0;

  get_char_colors(d->character);
  clear_screen(d);

  for (counter = 0; counter < NUM_CLASSES; counter++)
  {
    write_to_output(d, "%s%2d%s) %s%-20.20s %s", grn, counter, nrm, yel, CLSLIST_NAME(counter),
                    !(++columns % 3) ? "\r\n" : "");
  }
  write_to_output(d, "\r\n%s(You can choose 99 for random)", nrm);
  write_to_output(d, "\r\n%s(Set the classless MOBFLAG to turn off the class)", nrm);
  write_to_output(d, "\r\n%sEnter class number : ", nrm);
}

void medit_disp_size(struct descriptor_data *d)
{
  int i, columns = 0;
  char buf[MAX_INPUT_LENGTH] = {'\0'};

  clear_screen(d);
  for (i = -1; i < NUM_SIZES; i++)
  {
    snprintf(buf, sizeof(buf), "%2d) %-20.20s  %s", i,
             (i == SIZE_UNDEFINED) ? "DEFAULT" : size_names[i], !(++columns % 2) ? "\r\n" : "");
    write_to_output(d, "%s", buf);
  }
  write_to_output(d, "\r\nEnter size number (-1 for default): ");
}

/* Display attack types menu. */
static void medit_disp_attack_types(struct descriptor_data *d)
{
  int i;

  get_char_colors(d->character);
  clear_screen(d);

  for (i = 0; i < NUM_ATTACK_TYPES; i++)
  {
    write_to_output(d, "%s%2d%s) %s\r\n", grn, i, nrm, attack_hit_text[i].singular);
  }
  write_to_output(d, "Enter attack type : ");
}

/* Find mob flags that shouldn't be set by builders */
static bool medit_illegal_mob_flag(int fl)
{
  int i;

  /* add any other flags you dont want them setting */
  const int illegal_flags[] = {
      MOB_ISNPC,
      MOB_NOTDEADYET,
  };

  const int num_illegal_flags = sizeof(illegal_flags) / sizeof(int);

  for (i = 0; i < num_illegal_flags; i++)
    if (fl == illegal_flags[i])
      return (TRUE);

  return (FALSE);
}

/* Due to illegal mob flags not showing in the mob flags list,
   we need this to convert the list number back to flag value */
static int medit_get_mob_flag_by_number(int num)
{
  int i, count = 0;
  for (i = 0; i < NUM_MOB_FLAGS; i++)
  {
    if (medit_illegal_mob_flag(i))
      continue;
    if ((++count) == num)
      return i;
  }
  /* Return 'illegal flag' value */
  return -1;
}

/* Display mob-flags menu. */
static void medit_disp_mob_flags(struct descriptor_data *d)
{
  int i, count = 0, columns = 0;
  char flags[MAX_STRING_LENGTH] = {'\0'};

  get_char_colors(d->character);
  clear_screen(d);

  /* Mob flags has special handling to remove illegal flags from the list */
  for (i = 0; i < NUM_MOB_FLAGS; i++)
  {
    if (medit_illegal_mob_flag(i))
      continue;
    write_to_output(d, "%s%2d%s) %-20.20s  %s", grn, ++count, nrm, action_bits[i],
                    !(++columns % 2) ? "\r\n" : "");
  }

  sprintbitarray(MOB_FLAGS(OLC_MOB(d)), action_bits, AF_ARRAY_MAX, flags);
  write_to_output(d, "\r\nCurrent flags : %s%s%s\r\nEnter mob flags (0 to quit) : ", cyn, flags,
                  nrm);
}

/* Display affection flags menu. */
static void medit_disp_aff_flags(struct descriptor_data *d)
{
  char flags[MAX_STRING_LENGTH] = {'\0'};

  get_char_colors(d->character);
  clear_screen(d);
  /* +1 since AFF_FLAGS don't start at 0. */
  column_list(d->character, 0, affected_bits + 1, NUM_AFF_FLAGS - 1, TRUE);
  sprintbitarray(AFF_FLAGS(OLC_MOB(d)), affected_bits, AF_ARRAY_MAX, flags);
  write_to_output(d, "\r\nCurrent flags   : %s%s%s\r\nEnter aff flags (0 to quit) : ", cyn, flags,
                  nrm);
}

/* Display affection2 flags menu. */
static void medit_disp_aff2_flags(struct descriptor_data *d)
{
  char flags[MAX_STRING_LENGTH] = {'\0'};

  get_char_colors(d->character);
  clear_screen(d);
  /* +1 since AFF_FLAGS don't start at 0. */
  column_list(d->character, 0, affected2_bits + 1, NUM_AFF2_FLAGS - 1, TRUE);
  sprintbitarray(AFF2_FLAGS(OLC_MOB(d)), affected2_bits, AF_ARRAY_MAX, flags);
  write_to_output(d, "\r\nCurrent flags   : %s%s%s\r\nEnter aff2 flags (0 to quit) : ", cyn, flags,
                  nrm);
}

// needs to be fixed/finished

void delete_echo_entry(struct char_data *mob, int entry_num)
{
  int i = 0;

  // delete the entry, then decrement the entries that follow
  for (i = entry_num - 1; i < ECHO_COUNT(mob) - 1; i++)
  {
    if (ECHO_ENTRIES(mob)[i] != NULL)
      free(ECHO_ENTRIES(mob)[i]);
    ECHO_ENTRIES(mob)
    [i] = strdup(ECHO_ENTRIES(mob)[i + 1]);
  }
  // free(ECHO_ENTRIES(mob)[ECHO_COUNT(mob) - 1]);
  // ECHO_ENTRIES(mob)[ECHO_COUNT(mob) - 1] = NULL;
  ECHO_COUNT(mob)
  --;

  // if (ECHO_COUNT(mob) == 0) {
  // free(ECHO_ENTRIES(mob));
  // ECHO_ENTRIES(mob) = NULL;
  // }
}

/* Display alignment choices */
static void disp_align_menu(struct descriptor_data *d)
{
  int i = 0;

  get_char_colors(d->character);
  clear_screen(d);

  write_to_output(d, "\r\n");
  for (; i < NUM_ALIGNMENTS; i++)
  {
    write_to_output(d, "%d) %s\r\n", i, alignment_names[i]);
  }
  write_to_output(d, "\r\n");
}

/* Ability reference and editor. Most existing mechanics are configured elsewhere. */
#include "medit_monster_reference.h"
#define MEDIT_MONSTER_PETRIFY_EDIT 8925
#define MEDIT_MONSTER_REFERENCE 8811
#define MEDIT_MONSTER_CATEGORY_FIRST 8812
#define MEDIT_MONSTER_DAMAGE_EDIT 8816
#define MEDIT_MONSTER_BLEED_EDIT 8817
#define MEDIT_MONSTER_ATTACH_EDIT 8818
#define MEDIT_MONSTER_BLOOD_EDIT 8819
#define MEDIT_MONSTER_RAGE_EDIT 8820
#define MEDIT_MONSTER_BREATH_EDIT 8821
#define MEDIT_MONSTER_BURN_EDIT 8822
#define MEDIT_MONSTER_CONSTRICT_EDIT 8823
#define MEDIT_MONSTER_CURSE_EDIT 8824
#define MEDIT_MONSTER_DISEASE_EDIT 8825
#define MEDIT_MONSTER_DISTRACTION_EDIT 8826
#define MEDIT_MONSTER_FEAR_EDIT 8827
#define MEDIT_MONSTER_FEAR_RAY_EDIT 8828
#define MEDIT_MONSTER_ENERGY_EDIT 8829
#define MEDIT_MONSTER_ENTRAP_EDIT 8830
#define MEDIT_MONSTER_ENGULF_EDIT 8831
#define MEDIT_MONSTER_FAST_SWALLOW_EDIT 8832
#define MEDIT_MONSTER_SWALLOW_EDIT 8833
#define MEDIT_MONSTER_NEW_FOUR_EDIT 8834
#define MEDIT_MONSTER_NATURAL_EDIT 8838
#define MEDIT_MONSTER_PARALYSIS_EDIT 8839
#define MEDIT_MONSTER_POISON_EDIT 8840
#define MEDIT_MONSTER_CHARGE_EDIT 8841
#define MEDIT_MONSTER_MOVES_EDIT 8844
#define MEDIT_MONSTER_ROCK_TRAMPLE_EDIT 8848
#define MEDIT_MONSTER_DEFENSE_EDIT 8855
#define MEDIT_MONSTER_SENSE_EDIT 8878
#define MEDIT_MONSTER_ANATOMY_EDIT 8910

/* Saved sense indices 3, 12 and 18 are retired; menu numbers stay contiguous. */
static int medit_sense_storage_index(size_t index)
{
  return (int)(index + (index >= 3) + (index >= 11) + 2*(index >= 16));
}

/* Preserve saved indices after removing four abilities from this menu. */
static const int monster_anatomy_menu_indices[] = {0,3,4,6,7,8,9,10,12};

/* These offenses have settings in this menu. */
static bool medit_monster_ability_is_set(struct descriptor_data *d, int category, size_t index)
{
  if (category==3 && index<9) return OLC_MOB(d)->monster_anatomy[monster_anatomy_menu_indices[index]]!=0;
  if (category==2 && index<22) {
    if (index==17) return OLC_MOB(d)->monster_summon.vnum!=0;
    if (index==14) {
      int slot;
      if (OLC_MOB(d)->monster_senses[medit_sense_storage_index(index)]) return TRUE;
      for (slot=0;slot<4;slot++) if (OLC_MOB(d)->monster_magic[slot].spell) return TRUE;
      return FALSE;
    }
    return OLC_MOB(d)->monster_senses[medit_sense_storage_index(index)]!=0;
  }
  if (category==1) { struct char_data *mob=OLC_MOB(d);
    switch (index) { case 0: return mob->monster_amorphous; case 1: return mob->monster_resurrection_room;
      case 2: return mob->monster_channel_resistance; case 3: return mob->monster_dr_amount;
      case 4: return mob->monster_fast_healing; case 5: return mob->monster_ferocity;
      case 6: return mob->monster_fortification; case 7: return mob->monster_immunities;
      case 8: return mob->monster_incorporeal; case 9: return mob->monster_light_blindness;
      case 10: return mob->monster_light_sensitivity; case 11: return mob->monster_natural_invisibility;
      case 12: return mob->monster_negative_affinity; case 13: return mob->monster_poisonous_blood.type;
      case 14: return mob->monster_psychic_resilience; case 15: return mob->monster_regeneration;
      case 16: return GET_RESISTANCES(mob,DAM_FIRE)>0 || GET_RESISTANCES(mob,DAM_COLD)>0 || GET_RESISTANCES(mob,DAM_ACID)>0 || GET_RESISTANCES(mob,DAM_ELECTRIC)>0 || GET_RESISTANCES(mob,DAM_SOUND)>0;
      case 17: return mob->monster_rock_catching; case 18: return mob->monster_spell_resistance;
      case 19: return mob->monster_split_types; case 20: return mob->monster_sunlight_powerless;
      case 21: return GET_RESISTANCES(mob,DAM_FIRE)<0 || GET_RESISTANCES(mob,DAM_COLD)<0 || GET_RESISTANCES(mob,DAM_ACID)<0 || GET_RESISTANCES(mob,DAM_ELECTRIC)<0 || GET_RESISTANCES(mob,DAM_SOUND)<0;
      case 22: return mob->monster_water_dependency; default: return FALSE; } }
  return category == 0 && ((index == 0 && OLC_MOB(d)->monster_ability_damage.ability != 0) ||
                           (index == 1 && OLC_MOB(d)->monster_attach_chance != 0) ||
                           (index == 2 && OLC_MOB(d)->monster_bleed.chance != 0) ||
                           (index == 3 && OLC_MOB(d)->monster_blood_drain.dice != 0) ||
                           (index == 4 && OLC_MOB(d)->monster_blood_rage != 0) ||
                           (index == 5 && OLC_MOB(d)->monster_breath.type != 0) ||
                           (index == 6 && OLC_MOB(d)->monster_burn.die != 0) ||
                           (index == 7 && OLC_MOB(d)->monster_constrict_die != 0) ||
                           (index == 8 && OLC_MOB(d)->monster_curse.chance != 0) ||
                           (index == 9 && OLC_MOB(d)->monster_disease.type != 0) ||
                           (index == 10 && OLC_MOB(d)->monster_distraction_dc != 0) ||
                           (index == 11 && OLC_MOB(d)->monster_energy_drain.levels != 0) ||
                           (index == 13 && OLC_MOB(d)->monster_restriction[1].chance != 0) ||
                           (index == 12 && OLC_MOB(d)->monster_restriction[0].chance != 0) ||
                           (index == 14 && OLC_MOB(d)->monster_restriction[2].chance != 0) ||
                           (index == 34 && OLC_MOB(d)->monster_restriction[3].chance != 0) ||
                           (index == 15 && OLC_MOB(d)->monster_fear[0].type != 0) ||
                           (index == 16 && OLC_MOB(d)->monster_fear[1].type != 0) ||
                           (index == 40 && OLC_MOB(d)->monster_petrify.method) ||
                           (index == 17 && OLC_MOB(d)->monster_gaze.chance) ||
                           (index == 18 && OLC_MOB(d)->monster_grab_chance) ||
                           (index == 19 && OLC_MOB(d)->monster_heat_die) ||
                           (index == 20 && OLC_MOB(d)->monster_multiweapon_mastery) ||
                           (index == 21 && (OLC_MOB(d)->monster_natural.bite || OLC_MOB(d)->monster_natural.claw || OLC_MOB(d)->monster_natural.gore)) ||
                           (index == 22 && OLC_MOB(d)->monster_paralysis.chance) ||
                           (index == 23 && OLC_MOB(d)->monster_poison.type) ||
                           (index == 24 && OLC_MOB(d)->monster_pounce) ||
                           (index == 25 && OLC_MOB(d)->monster_powerful_blows) ||
                           (index == 26 && OLC_MOB(d)->monster_powerful_charge_die) ||
                           (index == 27 && OLC_MOB(d)->monster_displace[0].chance) ||
                           (index == 28 && OLC_MOB(d)->monster_displace[1].chance) ||
                           (index == 29 && (OLC_MOB(d)->monster_rake_count || OLC_MOB(d)->monster_rake_die)) ||
                           (index == 30 && OLC_MOB(d)->monster_rend_die) ||
                           (index == 31 && OLC_MOB(d)->monster_special[0].chance) ||
                           (index == 35 && OLC_MOB(d)->monster_special[1].chance) ||
                           (index == 32 && OLC_MOB(d)->monster_special[2].chance) ||
                           (index == 33 && OLC_MOB(d)->monster_special[3].chance) ||
                           (index == 36 && OLC_MOB(d)->monster_special[4].chance) ||
                           (index == 38 && OLC_MOB(d)->monster_special[5].chance) ||
                           (index == 39 && OLC_MOB(d)->monster_special[6].chance));
}

static void medit_monster_reference_menu(struct descriptor_data *d, int category)
{
  size_t n;
  get_char_colors(d->character);
  clear_screen(d);
  if (category < 0)
  {
    write_to_output(d, "%s--- Monster Abilities ---%s\r\n\r\n", cyn, nrm);
    for (n = 0; n < sizeof(monster_reference_categories) / sizeof(monster_reference_categories[0]); n++)
      write_to_output(d, "%s%zu%s) %s\r\n", grn, n + 1, nrm, monster_reference_categories[n].title);
    write_to_output(d, "\r\n%sQ%s) Back to medit\r\nEnter choice: ", grn, nrm);
    OLC_MODE(d) = MEDIT_MONSTER_REFERENCE;
  }
  else
  {
    const struct monster_reference_category *cat = &monster_reference_categories[category];
    write_to_output(d, "%s--- %s ---%s\r\n\r\n", cyn, cat->title, nrm);
    for (n = 0; n < cat->count; n++)
    {
      bool is_set = medit_monster_ability_is_set(d, category, n);
      write_to_output(d, "%s%2zu%s) %s%s%s%s%s\r\n", grn, n + 1, nrm,
                      cat->entries[n].name, cat->entries[n].implemented==2 ? " (limited)" : cat->entries[n].implemented ? "" : " (not implemented)",
                      is_set ? yel : "", is_set ? " (set)" : "", is_set ? nrm : "");
    }
    write_to_output(d, "\r\nType help <number or ability name> for a description; Q to go back.\r\n"
                    "Use delete <number> to clear a set ability. Existing mechanics may be configured elsewhere in medit.\r\n"
                    "Select an ability to edit it: ");
    OLC_MODE(d) = MEDIT_MONSTER_CATEGORY_FIRST + category;
  }
}

static void medit_monster_ability_help(struct descriptor_data *d, int category, size_t index);
static void medit_monster_petrify_menu(struct descriptor_data *d)
{
  struct char_data *mob=OLC_MOB(d); get_char_colors(d->character);
  write_to_output(d,"\r\n%s--- Petrify ---%s\r\n%sMethod%s: %s%d%s  %sChance%s: %s%d%%%s  %sSave%s: %s%d%s  %sDC%s: %s%d%s\r\n"
    "Method: 0 off, 1 gaze, 2 breath, 3 hit. Save: 0 Fortitude, 1 Reflex, 2 Will, 3 poison, 4 death.\r\n"
    "Set method <0-3>, chance <1-100>, save <0-4>, dc <1-100>; Q returns: ",
    cyn,nrm,grn,nrm,yel,mob->monster_petrify.method,nrm,grn,nrm,yel,mob->monster_petrify.chance,nrm,
    grn,nrm,yel,mob->monster_petrify.save,nrm,grn,nrm,yel,mob->monster_petrify.dc,nrm);
  OLC_MODE(d)=MEDIT_MONSTER_PETRIFY_EDIT;
}
static void medit_monster_contain_menu(struct descriptor_data *d, int which)
{
  struct char_data *mob=OLC_MOB(d);
  int index=which==0 ? 12 : which==2 ? 14 : 34;
  get_char_colors(d->character);
  medit_monster_ability_help(d,0,index);
  if (which==2)
  {
    write_to_output(d,"%schance%s: %s%d%%%s\r\n"
                    "Requires Swallow Whole. Set using: chance <0-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_restriction[which].chance,nrm,grn,nrm);
    OLC_MODE(d)=MEDIT_MONSTER_FAST_SWALLOW_EDIT;
    return;
  }
  if (which==3)
  {
    write_to_output(d,"%schance%s: %s%d%%%s  %sdie%s: %s1d%d%s\r\n"
                    "Set using: chance <0-100>, die <1-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_restriction[which].chance,nrm,
                    grn,nrm,yel,mob->monster_restriction[which].die,nrm,grn,nrm);
    OLC_MODE(d)=MEDIT_MONSTER_SWALLOW_EDIT;
    return;
  }
  write_to_output(d,"%schance%s: %s%d%%%s  %sdc%s: %s%d%s  %sdie%s: %s1d%d%s\r\n"
                  "Set using: chance <0-100>, dc <1-100>, die <1-100>; %sQ%s to return: ",
                  grn,nrm,yel,mob->monster_restriction[which].chance,nrm,grn,nrm,yel,mob->monster_restriction[which].dc,nrm,
                  grn,nrm,yel,mob->monster_restriction[which].die,nrm,grn,nrm);
  OLC_MODE(d)=which==0 ? MEDIT_MONSTER_ENGULF_EDIT : which==2 ? MEDIT_MONSTER_FAST_SWALLOW_EDIT : MEDIT_MONSTER_SWALLOW_EDIT;
}
static void medit_monster_entrap_menu(struct descriptor_data *d)
{
  struct char_data *mob=OLC_MOB(d);
  get_char_colors(d->character);
  medit_monster_ability_help(d,0,13);
  write_to_output(d,"%schance%s: %s%d%%%s  %sdc%s: %s%d%s  %sduration%s: %s%d minutes%s\r\n"
                  "%shp%s: %s%d%s  %shardness%s: %s%d%s\r\n"
                  "Set using: chance <0-100>, dc <1-100>, duration <1-100>, hp <1-1000>, hardness <0-100>; %sQ%s to return: ",
                  grn,nrm,yel,mob->monster_restriction[1].chance,nrm,grn,nrm,yel,mob->monster_restriction[1].dc,nrm,
                  grn,nrm,yel,mob->monster_restriction[1].duration,nrm,
                  grn,nrm,yel,mob->monster_entrap_hp ? mob->monster_entrap_hp : 10,nrm,
                  grn,nrm,yel,mob->monster_entrap_hardness,nrm,grn,nrm);
  OLC_MODE(d)=MEDIT_MONSTER_ENTRAP_EDIT;
}
static void medit_monster_energy_menu(struct descriptor_data *d)
{
  struct char_data *mob=OLC_MOB(d);
  get_char_colors(d->character);
  medit_monster_ability_help(d,0,11);
  write_to_output(d,"%slevels%s: %s%d%s  %sdc%s: %s%d%s\r\n"
                  "Set using: levels <0-20> (0 disables), dc <1-100>; %sQ%s to return: ",
                  grn,nrm,yel,mob->monster_energy_drain.levels,nrm,
                  grn,nrm,yel,mob->monster_energy_drain.dc,nrm,grn,nrm);
  OLC_MODE(d)=MEDIT_MONSTER_ENERGY_EDIT;
}
static void medit_monster_fear_menu(struct descriptor_data *d, int index)
{
  struct char_data *mob=OLC_MOB(d);
  int which=index==16;
  get_char_colors(d->character);
  medit_monster_ability_help(d,0,index);
  if (index==10)
  {
    write_to_output(d,"%sdc%s: %s%d%s (Fortitude; 0 disables)\r\nSet using: dc <0-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_distraction_dc,nrm,grn,nrm);
    OLC_MODE(d)=MEDIT_MONSTER_DISTRACTION_EDIT;
    return;
  }
  write_to_output(d,"%stype%s: %s%d%s  %schance%s: %s%d%%%s  %sdc%s: %s%d%s\r\n"
                  "%sduration%s: %s%d rounds%s  %srecharge%s: %s%d rounds%s\r\n"
                  "Type: 0=off, 1=%s%s. Save: Will.\r\n"
                  "Set using: type, chance, dc, duration, recharge followed by a number; %sQ%s to return: ",
                  grn,nrm,yel,mob->monster_fear[which].type,nrm,grn,nrm,yel,mob->monster_fear[which].chance,nrm,
                  grn,nrm,yel,mob->monster_fear[which].dc,nrm,grn,nrm,yel,mob->monster_fear[which].duration,nrm,
                  grn,nrm,yel,mob->monster_fear[which].recharge,nrm,which ? "cone" : "aura",
                  which ? ", 2=ray" : "",grn,nrm);
  OLC_MODE(d)=which ? MEDIT_MONSTER_FEAR_RAY_EDIT : MEDIT_MONSTER_FEAR_EDIT;
}

/* Shared descriptions explain the ability only; keep menu navigation instructions
 * in the surrounding menu so they do not appear inside configuration screens. */
static void medit_monster_ability_help(struct descriptor_data *d, int category, size_t index)
{
  const struct monster_reference_entry *entry = &monster_reference_categories[category].entries[index];
  const char *text = entry->description;
  get_char_colors(d->character);
  write_to_output(d, "\r\n%s--- %s: Help ---%s\r\n", cyn, entry->name, nrm);
  while (*text)
  {
    const char *end = text;
    const char *last_space = NULL;
    while (*end && *end != '\n' && end - text < 76)
    {
      if (*end == ' ') last_space = end;
      end++;
    }
    if (*end && *end != '\n' && last_space) end = last_space;
    write_to_output(d, "%.*s\r\n", (int)(end - text), text);
    text = end;
    while (*text == ' ' || *text == '\n') text++;
  }
  write_to_output(d, "%s------------------------------%s\r\n\r\n", cyn, nrm);
}

static void medit_monster_damage_menu(struct descriptor_data *d)
{
  struct char_data *mob = OLC_MOB(d);
  static const char *abilities[] = {"Disabled", "Strength", "Dexterity", "Constitution", "Intelligence", "Wisdom", "Charisma"};
  static const char *saves[] = {"Fortitude", "Reflex", "Will", "Poison", "Death"};
  get_char_colors(d->character);
  medit_monster_ability_help(d, 0, 0);
  write_to_output(d, "%sability%s: %s%s%s (0=disabled, 1=Str, 2=Dex, 3=Con, 4=Int, 5=Wis, 6=Cha)\r\n",
                  grn, nrm, yel, abilities[mob->monster_ability_damage.ability], nrm);
  write_to_output(d, "%schance%s: %s%d%%%s   %sdie%s: %s1d%d%s   %ssave%s: %s%s%s\r\n",
                  grn, nrm, yel, mob->monster_ability_damage.chance, nrm,
                  grn, nrm, yel, mob->monster_ability_damage.die, nrm,
                  grn, nrm, yel, saves[mob->monster_ability_damage.save], nrm);
  write_to_output(d, "%sdc%s: %s%d%s   %stype%s: %s%s%s\r\n",
                  grn, nrm, yel, mob->monster_ability_damage.dc, nrm,
                  grn, nrm, yel, mob->monster_ability_damage.drain ? "drain" : "damage", nrm);
  write_to_output(d, "Set using: ability <0-6>, chance <0-100>, die <1-100>, "
                  "save <0-4>, dc <1-100>, type <damage|drain>\r\n"
                  "Saves: 0=Fortitude, 1=Reflex, 2=Will, 3=Poison, 4=Death. %sQ%s to return: ", grn, nrm);
  OLC_MODE(d) = MEDIT_MONSTER_DAMAGE_EDIT;
}

static void medit_monster_bleed_menu(struct descriptor_data *d)
{
  struct char_data *mob = OLC_MOB(d);
  get_char_colors(d->character);
  medit_monster_ability_help(d, 0, 2);
  write_to_output(d, "%schance%s: %s%d%%%s   %sdice%s: %s1d%d%s\r\n"
                  "Set using: chance <0-100>, dice <1-100> (die size); %sQ%s to return: ",
                  grn, nrm, yel, mob->monster_bleed.chance, nrm,
                  grn, nrm, yel, mob->monster_bleed.sides, nrm, grn, nrm);
  OLC_MODE(d) = MEDIT_MONSTER_BLEED_EDIT;
}

static void medit_monster_attach_menu(struct descriptor_data *d)
{
  get_char_colors(d->character);
  medit_monster_ability_help(d, 0, 1);
  write_to_output(d, "%schance%s: %s%d%%%s\r\nSet using: chance <0-100>; %sQ%s to return: ",
                  grn, nrm, yel, OLC_MOB(d)->monster_attach_chance, nrm, grn, nrm);
  OLC_MODE(d) = MEDIT_MONSTER_ATTACH_EDIT;
}

static void medit_monster_blood_menu(struct descriptor_data *d)
{
  struct char_data *mob = OLC_MOB(d);
  get_char_colors(d->character);
  medit_monster_ability_help(d, 0, 3);
  write_to_output(d, "%sdice%s: %s1d%d%s (0 disables)\r\n"
                  "Set using: dice <0-100> (die size); %sQ%s to return: ",
                  grn, nrm, yel, mob->monster_blood_drain.dice ? mob->monster_blood_drain.sides : 0,
                  nrm, grn, nrm);
  OLC_MODE(d) = MEDIT_MONSTER_BLOOD_EDIT;
}

static void medit_monster_new_offense_menu(struct descriptor_data *d, int index)
{
  struct char_data *mob = OLC_MOB(d);
  get_char_colors(d->character);
  medit_monster_ability_help(d, 0, index);
  if (index == 4)
    write_to_output(d, "%senabled%s: %s%s%s\r\nSet using: enabled <0-1>; %sQ%s to return: ",
                    grn, nrm, yel, mob->monster_blood_rage ? "yes" : "no", nrm, grn, nrm);
  else if (index == 5)
    write_to_output(d, "%stype%s: %s%d%s   %schance%s: %s%d%%%s   %srecharge%s: %s%d rounds%s\r\n"
                    "Types: 0=off, 1=fire, 2=cold, 3=electricity, 4=acid, 5=gas.\r\n"
                    "Set using: type <0-5>, chance <0-100>, recharge <1-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_breath.type,nrm, grn,nrm,yel,mob->monster_breath.chance,nrm,
                    grn,nrm,yel,mob->monster_breath.recharge,nrm,grn,nrm);
  else if (index == 6)
    write_to_output(d, "%sdice%s: %s1d%d%s   %sdc%s: %s%d%s\r\n"
                    "Set using: dice <0-100> (die size; 0 disables), dc <1-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_burn.die,nrm,grn,nrm,yel,mob->monster_burn.dc,nrm,grn,nrm);
  else if (index == 7)
    write_to_output(d, "%sdice%s: %s1d%d%s\r\nSet using: dice <0-100> (die size; 0 disables); %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_constrict_die,nrm,grn,nrm);
  else if (index == 8)
    write_to_output(d, "%schance%s: %s%d%%%s   %sdc%s: %s%d%s\r\nSet using: chance <0-100>, dc <1-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_curse.chance,nrm,grn,nrm,yel,mob->monster_curse.dc,nrm,grn,nrm);
  else
    write_to_output(d, "%stype%s: %s%d%s   %schance%s: %s%d%%%s   %sdc%s: %s%d%s\r\n"
                    "Types: 0=off, 1=blinding sickness, 2=cackle fever, 3=filth fever, 4=mindfire,\r\n"
                    "       5=red ache, 6=shakes, 7=slimy doom, 8=bubonic plague,\r\n"
                    "       9=demon fever, 10=devil chills, 11=leprosy, 12=mummy rot,\r\n"
                    "       13=dementia dust. Saves: Fortitude.\r\n"
                    "Set using: type <0-13>, chance <0-100>, dc <1-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_disease.type,nrm,grn,nrm,yel,mob->monster_disease.chance,nrm,
                    grn,nrm,yel,mob->monster_disease.dc,nrm,grn,nrm);
  OLC_MODE(d) = index == 7 ? MEDIT_MONSTER_CONSTRICT_EDIT : index == 8 ? MEDIT_MONSTER_CURSE_EDIT :
                index == 9 ? MEDIT_MONSTER_DISEASE_EDIT : MEDIT_MONSTER_RAGE_EDIT + (index - 4);
}

static void medit_monster_four_menu(struct descriptor_data *d, int index)
{
  struct char_data *mob = OLC_MOB(d);
  get_char_colors(d->character);
  medit_monster_ability_help(d, 0, index);
  if (index == 17)
    write_to_output(d, "%schance%s: %s%d%%%s   %sdc%s: %s%d%s   %sduration%s: %s%d rounds%s\r\n"
                    "Set using: chance <0-100>, dc <1-100>, duration <1-100>\r\n%sQ%s to return: ",
                    grn,nrm,yel,mob->monster_gaze.chance,nrm,grn,nrm,yel,mob->monster_gaze.dc,nrm,
                    grn,nrm,yel,mob->monster_gaze.duration,nrm,grn,nrm);
  else if (index == 18)
    write_to_output(d, "%schance%s: %s%d%%%s\r\nSet using: chance <0-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_grab_chance,nrm,grn,nrm);
  else if (index == 19)
    write_to_output(d, "%sdie%s: %s1d%d%s\r\nSet using: die <0-100> (0 disables); %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_heat_die,nrm,grn,nrm);
  else
    write_to_output(d, "%senabled%s: %s%s%s\r\nSet using: enabled <0-1>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_multiweapon_mastery ? "yes" : "no",nrm,grn,nrm);
  OLC_MODE(d) = MEDIT_MONSTER_NEW_FOUR_EDIT + index - 17;
}

static void medit_monster_two_menu(struct descriptor_data *d, bool paralysis)
{
  struct char_data *mob=OLC_MOB(d);
  get_char_colors(d->character);
  medit_monster_ability_help(d,0,paralysis ? 22 : 21);
  if (paralysis)
    write_to_output(d,"%schance%s: %s%d%%%s   %sdc%s: %s%d%s\r\n"
                    "%sduration%s: %s%d rounds%s   %srecharge%s: %s%d rounds%s\r\n"
                    "Set using: chance <0-100>, dc <1-100>, duration <1-100>,\r\n"
                    "           recharge <1-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_paralysis.chance,nrm,grn,nrm,yel,mob->monster_paralysis.dc,nrm,
                    grn,nrm,yel,mob->monster_paralysis.duration,nrm,grn,nrm,yel,mob->monster_paralysis.recharge,nrm,grn,nrm);
  else
    write_to_output(d,"%sbite%s: %s%d%s   %sclaw%s: %s%d%s   %sgore%s: %s%d%s\r\n"
                    "Set using: bite, claw or gore <0-4>; all zero disables. %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_natural.bite,nrm,grn,nrm,yel,mob->monster_natural.claw,nrm,
                    grn,nrm,yel,mob->monster_natural.gore,nrm,grn,nrm);
  OLC_MODE(d)=paralysis ? MEDIT_MONSTER_PARALYSIS_EDIT : MEDIT_MONSTER_NATURAL_EDIT;
}

static void medit_monster_poison_list(struct descriptor_data *d)
{
  int i;
  write_to_output(d, "%sAvailable poisons%s\r\n", cyn, nrm);
  for (i=POISON_TYPE_START; i<=POISON_TYPE_END; i++)
  {
    int number=i-POISON_TYPE_START+1;
    const char *name=spell_info[i].name ? spell_info[i].name : "unknown";
    write_to_output(d,"%s%2d%s) %-29.29s%s", grn,number,nrm,name,
                    number % 2 && i<POISON_TYPE_END ? "  " : "\r\n");
  }
}

static void medit_monster_poison_menu(struct descriptor_data *d)
{
  struct char_data *mob=OLC_MOB(d);
  static const char *saves[] = {"Fortitude", "Reflex", "Will", "Poison", "Death"};
  const char *delivery = mob->monster_poison.delivery == 1 ? "contact" :
                         mob->monster_poison.delivery == 2 ? "injury" : "unset";
  const char *save = mob->monster_poison.save >= 0 && mob->monster_poison.save < 5
                       ? saves[mob->monster_poison.save] : "unknown";
  get_char_colors(d->character);
  medit_monster_ability_help(d,0,23);
  medit_monster_poison_list(d);
  write_to_output(d,"\r\n%stype%s: %s%d%s   %sdelivery%s: %s%s%s   %schance%s: %s%d%%%s\r\n"
                  "%ssave%s: %s%s%s   %sdc%s: %s%d%s\r\n\r\n"
                  "Delivery: 1=contact, 2=injury\r\n"
                  "Saves:    0=Fortitude, 1=Reflex, 2=Will, 3=Poison, 4=Death\r\n"
                  "Set using: type <0-%d>, delivery <1-2>, chance <0-100>,\r\n"
                  "           save <0-4>, dc <1-100>\r\n"
                  "Use %shelp <number>%s for poison details; %sQ%s to return: ",
                  grn,nrm,yel,mob->monster_poison.type,nrm,grn,nrm,yel,delivery,nrm,
                  grn,nrm,yel,mob->monster_poison.chance,nrm,grn,nrm,yel,save,nrm,
                  grn,nrm,yel,mob->monster_poison.dc,nrm,POISON_TYPE_END-POISON_TYPE_START+1,
                  grn,nrm,grn,nrm);
  OLC_MODE(d)=MEDIT_MONSTER_POISON_EDIT;
}

static void medit_monster_poison_help(struct descriptor_data *d, int number)
{
  static const char *effects[] = {
    "1d2 Constitution penalty for 10 rounds.",
    "1d4 Constitution penalty for 10 rounds.",
    "1d6 Constitution penalty for 10 rounds.",
    "1d2 Strength penalty for 10 rounds.",
    "1d4 Strength penalty for 10 rounds.",
    "1d6 Strength penalty for 10 rounds.",
    "1d2 Dexterity penalty for 10 rounds.",
    "1d4 Dexterity penalty for 10 rounds.",
    "1d6 Dexterity penalty for 10 rounds.",
    "1d2 Intelligence penalty for 10 rounds.",
    "1d4 Intelligence penalty for 10 rounds.",
    "1d6 Intelligence penalty for 10 rounds.",
    "1d2 Wisdom penalty for 10 rounds.",
    "1d4 Wisdom penalty for 10 rounds.",
    "1d6 Wisdom penalty for 10 rounds.",
    "1d2 Charisma penalty for 10 rounds.",
    "1d4 Charisma penalty for 10 rounds.",
    "1d6 Charisma penalty for 10 rounds.",
    "Stunned for 1d3 rounds, unless immune to stunning.",
    "Stunned for 1d3+1 rounds, unless immune to stunning.",
    "Stunned for 1d3+2 rounds, unless immune to stunning.",
    "1d4 Strength and 1d4 Constitution penalties for 10 rounds.",
    "1d4 Strength and 1d6 Constitution penalties for 10 rounds.",
    "1d3 Dexterity and 1d3 Constitution penalties for 10 rounds;\r\n"
    "also stunned for 1d3 rounds unless immune to stunning.",
    "1d6 Dexterity penalty for 10 rounds.",
    "1 Constitution penalty for 10 rounds.",
    "1d3 Constitution penalty for 10 rounds.",
    "1d6 Constitution penalty for 10 rounds."
  };
  const char *name, *spell_damage;
  get_char_colors(d->character);
  if (number < 1 || number > (int)(sizeof(effects)/sizeof(effects[0])))
  {
    write_to_output(d, "Enter help followed by a poison number from 1 to %d: ",
                    (int)(sizeof(effects)/sizeof(effects[0])));
    return;
  }
  name = spell_info[POISON_TYPE_START + number - 1].name;
  if (number <= 18)
    spell_damage = number % 3 == 1 ? "1d6 poison" : number % 3 == 2 ? "2d6 poison" : "3d6 poison";
  else if (number == 22)
    spell_damage = "2d6 poison";
  else if (number == 23)
    spell_damage = "3d6 poison";
  else if (number == 24 || number == 25)
    spell_damage = "1d6 poison";
  else
    spell_damage = "none defined";
  write_to_output(d, "\r\n%s--- %s --- %s\r\n%s\r\n"
                  "%sPoison spell damage%s: %s%s%s (base, before saves and resistance)\r\n"
                  "These are base effects after a failed configured save.\r\n"
                  "Poison immunity and cures apply. Duration bonuses may extend them.\r\n"
                  "The monster ability does not apply the poison spell damage above.\r\n"
                  "Constitution penalties may reduce maximum HP; the attack deals\r\n"
                  "its normal damage separately.\r\n"
                  "%s------------------------------%s\r\n"
                  "Enter another field or %shelp <number>%s; %sQ%s to return: ",
                  cyn, name ? name : "Unknown poison", nrm, effects[number-1],
                  grn, nrm, yel, spell_damage, nrm,
                  cyn, nrm, grn, nrm, grn, nrm);
}

static void medit_monster_charge_menu(struct descriptor_data *d, int index)
{
  struct char_data *mob=OLC_MOB(d);
  get_char_colors(d->character);
  medit_monster_ability_help(d,0,index);
  if (index==24)
    write_to_output(d,"%senabled%s: %s%s%s\r\nSet using: enabled <0-1>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_pounce ? "yes" : "no",nrm,grn,nrm);
  else if (index==25)
    write_to_output(d,"%sbonus%s: %s+%d%s\r\nSet using: bonus <0-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_powerful_blows,nrm,grn,nrm);
  else
    write_to_output(d,"%sdie%s: %s1d%d%s\r\nSet using: die <0-100> (0 disables); %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_powerful_charge_die,nrm,grn,nrm);
  OLC_MODE(d)=MEDIT_MONSTER_CHARGE_EDIT+index-24;
}

static void medit_monster_moves_menu(struct descriptor_data *d,int index)
{
  struct char_data *mob=OLC_MOB(d);
  get_char_colors(d->character); medit_monster_ability_help(d,0,index);
  if (index==27 || index==28)
  {
    int which=index-27;
    write_to_output(d,"%schance%s: %s%d%%%s   %sfeet%s: %s%d%s\r\nSet using: chance <0-100>, feet <1-100>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_displace[which].chance,nrm,grn,nrm,yel,mob->monster_displace[which].feet,nrm,grn,nrm);
  }
  else if (index==29)
    write_to_output(d,"%sattacks%s: %s%d%s   %sdie%s: %s%d%s\r\n"
                    "Set using: attacks <0-4> (0 disables), die <0-100>\r\n"
                    "Die 0 uses size-based claw damage; otherwise each claw deals 1dN. %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_rake_count,nrm,grn,nrm,yel,mob->monster_rake_die,nrm,grn,nrm);
  else
    write_to_output(d,"%sdie%s: %s1d%d%s\r\nSet using: die <0-100> (0 disables); %sQ%s to return: ",grn,nrm,yel,mob->monster_rend_die,nrm,grn,nrm);
  OLC_MODE(d)=MEDIT_MONSTER_MOVES_EDIT+index-27;
}

static void medit_monster_rock_trample_menu(struct descriptor_data *d, int which)
{
  struct char_data *mob=OLC_MOB(d);
  static const int indexes[] = {31,35,32,33,36,38,39};
  get_char_colors(d->character); medit_monster_ability_help(d,0,indexes[which]);
  write_to_output(d,"%schance%s: %s%d%%%s",grn,nrm,yel,mob->monster_special[which].chance,nrm);
  if (which!=2 && which!=4)
    write_to_output(d,"   %s%s%s: %s%d%s",grn,which==5 ? "duration (ticks)" : "die (1dN)",nrm,yel,mob->monster_special[which].die,nrm);
  if (which!=4)
    write_to_output(d,"   %srecharge%s: %s%d rounds%s",grn,nrm,yel,mob->monster_special[which].recharge,nrm);
  write_to_output(d,"\r\n");
  if (which == 1 || which >= 5)
    write_to_output(d,"%sdc%s: %s%d%s (Reflex)\r\n",grn,nrm,yel,mob->monster_special[which].dc,nrm);
  write_to_output(d,"Set using: chance <0-100>%s%s%s; %sQ%s to return: ",
                  (which!=2 && which!=4) ? ", die <1-100>" : "",
                  (which!=4) ? ", recharge <1-100>" : "",
                  (which==1 || which>=5) ? ", dc <1-100>" : "",grn,nrm);
  OLC_MODE(d)=MEDIT_MONSTER_ROCK_TRAMPLE_EDIT+which;
}

static void medit_monster_defense_menu(struct descriptor_data *d, int which)
{
  struct char_data *mob=OLC_MOB(d);
  const char *names[]={"enabled","room","bonus","amount","amount","enabled","chance","selected","enabled","enabled","enabled","enabled","enabled","type","enabled","amount","values","enabled","amount","types","enabled","values","enabled"};
  int values[]={mob->monster_amorphous,mob->monster_resurrection_room,mob->monster_channel_resistance,mob->monster_dr_amount,mob->monster_fast_healing,mob->monster_ferocity,mob->monster_fortification,mob->monster_immunities,mob->monster_incorporeal,mob->monster_light_blindness,mob->monster_light_sensitivity,mob->monster_natural_invisibility,mob->monster_negative_affinity,mob->monster_poisonous_blood.type,mob->monster_psychic_resilience,mob->monster_regeneration,0,mob->monster_rock_catching,mob->monster_spell_resistance,mob->monster_split_types,mob->monster_sunlight_powerless,0,mob->monster_water_dependency};
  get_char_colors(d->character); medit_monster_ability_help(d,1,which);
  if (which!=7 && which!=16 && which!=21) write_to_output(d,"%s%s%s: %s%d%s\r\n",grn,names[which],nrm,yel,values[which],nrm);
  if (which==3) write_to_output(d,"%sbypass%s: %s%d%s\r\n"
      "  0 none     1 magic      2 silver     3 cold iron\r\n"
      "  4 adamantine  5 good   6 evil       7 lawful\r\n"
      "  8 chaotic  9 bludgeon  10 slashing  11 piercing\r\n",grn,nrm,yel,mob->monster_dr_bypass,nrm);
  if (which==7) {
    const char *labels[]={"fire","cold","acid","electricity","sonic","poison","disease","paralysis","sleep"};
    int j;
    write_to_output(d,"\r\n");
    for (j=0;j<9;j++) write_to_output(d,"%s%2d%s) %-12s %s%-3s%s%s",grn,j+1,nrm,labels[j],yel,(mob->monster_immunities & (1<<j)) ? "ON" : "off",nrm,j%2 ? "\r\n" : "    ");
    write_to_output(d,"\r\nMultiple immunities can be ON at once. Use toggle <1-9> to change each one; %sQ%s to return: ",grn,nrm);
    OLC_MODE(d)=MEDIT_MONSTER_DEFENSE_EDIT+which; return;
  }
  if (which==13) {
    write_to_output(d,"\r\n");
    medit_monster_poison_list(d);
    write_to_output(d,"\r\n");
    write_to_output(d,"%schance%s: %s%d%%%s  %ssave%s: %s%d%s  %sdc%s: %s%d%s\r\n"
                    "Save: 0 Fortitude, 1 Reflex, 2 Will, 3 poison, 4 death.\r\n"
                    "Set type <0-%d>, chance <0-100>, save <0-4>, dc <1-100>.\r\n"
                    "Use help <poison number> to inspect a poison; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_poisonous_blood.chance,nrm,grn,nrm,yel,mob->monster_poisonous_blood.save,nrm,
                    grn,nrm,yel,mob->monster_poisonous_blood.dc,nrm,POISON_TYPE_END-POISON_TYPE_START+1,grn,nrm);
    OLC_MODE(d)=MEDIT_MONSTER_DEFENSE_EDIT+which; return;
  }
  if (which==15) {
    write_to_output(d,"%sbypass%s: %s%d%s  (1 fire, 2 acid, 4 cold, 8 electricity, 16 sonic; add values)\r\n"
                    "Set amount <0-100>, bypass <0-31>; %sQ%s to return: ",grn,nrm,yel,mob->monster_regen_bypass,nrm,grn,nrm);
    OLC_MODE(d)=MEDIT_MONSTER_DEFENSE_EDIT+which; return;
  }
  if (which==16 || which==21) {
    const char *labels[]={"fire","cold","acid","electric","sonic"};
    const int types[]={DAM_FIRE,DAM_COLD,DAM_ACID,DAM_ELECTRIC,DAM_SOUND}; int j;
    for (j=0;j<5;j++) { int n=GET_RESISTANCES(mob,types[j]);
      write_to_output(d,"%s%-10s%s %s%3d%%%s%s",grn,labels[j],nrm,yel,which==16 ? MAX(0,n) : MAX(0,-n),nrm,j%2 ? "\r\n" : "    "); }
    write_to_output(d,"\r\nSet fire, cold, acid, electric or sonic <0-100> percent; %sQ%s to return: ",grn,nrm);
    OLC_MODE(d)=MEDIT_MONSTER_DEFENSE_EDIT+which; return;
  }
  if (which==19) {
    write_to_output(d,"%sminimum HP%s: %s%d%s\r\nTypes: 1 slashing, 2 piercing, 4 electricity (add values).\r\nSet types <0-7>, hp <2-10000>; %sQ%s to return: ",
                    grn,nrm,yel,mob->monster_split_min_hp,nrm,grn,nrm);
    OLC_MODE(d)=MEDIT_MONSTER_DEFENSE_EDIT+which; return;
  }
  if (which==18) { write_to_output(d,"Set amount <0-100>; %sQ%s to return: ",grn,nrm); OLC_MODE(d)=MEDIT_MONSTER_DEFENSE_EDIT+which; return; }
  if (which==0) write_to_output(d,"Set enabled <0-1>; ");
  else if (which==1) write_to_output(d,"Set room <vnum> (0 disables); ");
  else if (which==2) write_to_output(d,"Set bonus <0-100>; ");
  else if (which==3) write_to_output(d,"Set amount <0-100>, bypass <0-11>; ");
  else if (which==4) write_to_output(d,"Set amount <0-100> hp/round; ");
  else if (which==6) write_to_output(d,"Set chance <0-100> percent; ");
  else write_to_output(d,"Set enabled <0-1>; ");
  write_to_output(d,"%sQ%s to return: ",grn,nrm);
  OLC_MODE(d)=MEDIT_MONSTER_DEFENSE_EDIT+which;
}

static void medit_monster_sense_menu(struct descriptor_data *d, int which)
{
  struct char_data *mob=OLC_MOB(d);
  bool range=which==1 || which==2 || which==7 || which==9 || which==10 || which==11 || which==15 || which==17 || which>=22;
  const char *field=range ? "range" : (which==6 || which==8 || which==14 || which==20) ? "dc" : which==13 ? "animal" : which==16 ? "pool" : "enabled";
  get_char_colors(d->character); medit_monster_ability_help(d,2,which<3 ? which : which<12 ? which-1 : which<20 ? which-2 : which-4);
  if (which==21) {
    write_to_output(d,"%sMob vnum%s: %s%d%s  %sChance%s: %s%d%%%s  %sCount%s: %s%d%s  %sDuration%s: %s%d rounds%s\r\n",
      grn,nrm,yel,mob->monster_summon.vnum,nrm,grn,nrm,yel,mob->monster_summon.chance,nrm,
      grn,nrm,yel,mob->monster_summon.count,nrm,grn,nrm,yel,mob->monster_summon.duration,nrm);
    write_to_output(d,"Set vnum <mob>, chance <1-100>, count <1-5>, duration <1-100>; Q to return: ");
    OLC_MODE(d)=MEDIT_MONSTER_SENSE_EDIT+which; return;
  }
  write_to_output(d,"%s%s%s: %s%d%s%s\r\n",grn,field,nrm,yel,mob->monster_senses[which],nrm,range ? " feet" : "");
  if (which==13) write_to_output(d,"%sAnimals:%s 1 wolf, 2 bear, 3 rat, 4 boar, 5 cat. 0 disables.\r\n",cyn,nrm);
  write_to_output(d,"Set %s <%s>; %sQ%s to return: ",field,range ? "0-500" : (which==6 || which==8 || which==14 || which==20 || which==16) ? "0-100" : which==13 ? "0-5" : "0-1",grn,nrm);
  if (which==16) {
    int slot;
    write_to_output(d,"\r\n%sSlot  Spell                         %s\r\n",cyn,"point cost");
    for (slot=0;slot<4;slot++) {
      int spell=mob->monster_magic[slot].spell;
      write_to_output(d,"%s%4d  %-28.28s %3d%s\r\n",yel,slot+1,spell ? spell_name(spell) : "(empty)",mob->monster_magic[slot].cost,nrm);
    }
    write_to_output(d,"Set slot <1-4> <spell number> <point cost 1-100>; slot <1-4> 0 0 clears. Character-target spells only; beneficial spells target the caster.\r\n");
  }
  OLC_MODE(d)=MEDIT_MONSTER_SENSE_EDIT+which;
}

static void medit_monster_anatomy_menu(struct descriptor_data *d, int which)
{
  const char *field=(which==3 || which==6 || which==9) ? "speed" : which==8 ? "factor" : "enabled";
  int index;
  for (index=0;index<9 && monster_anatomy_menu_indices[index]!=which;index++) {}
  if (index==9) return;
  get_char_colors(d->character); medit_monster_ability_help(d,3,index);
  write_to_output(d,"%s%s%s: %s%d%s\r\nSet %s <%s>; %sQ%s to return: ",grn,field,nrm,yel,
    OLC_MOB(d)->monster_anatomy[which],nrm,field,which==8 ? "0-10" :
    (which==3 || which==6 || which==9) ? "0-500 feet" : "0-1",grn,nrm);
  OLC_MODE(d)=MEDIT_MONSTER_ANATOMY_EDIT+which;
}

static void medit_monster_reference_parse(struct descriptor_data *d, char *arg)
{
  int category = OLC_MODE(d) - MEDIT_MONSTER_CATEGORY_FIRST;
  size_t n;
  while (*arg && isspace((unsigned char)*arg)) arg++;
  if (OLC_MODE(d)>=MEDIT_MONSTER_ANATOMY_EDIT && OLC_MODE(d)<MEDIT_MONSTER_ANATOMY_EDIT+13) {
    int which=OLC_MODE(d)-MEDIT_MONSTER_ANATOMY_EDIT, number,used=0;
    bool speed=which==3 || which==6 || which==9;
    const char *expected=speed ? "speed" : which==8 ? "factor" : "enabled";
    char field[32];
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,3); return; }
    if (sscanf(arg,"%31s %d %n",field,&number,&used)!=2 || arg[used] || strcasecmp(field,expected) || number<0 ||
        number>(speed ? 500 : which==8 ? 10 : 1))
    { write_to_output(d,"Invalid field or value: "); return; }
    OLC_MOB(d)->monster_anatomy[which]=number; OLC_VAL(d)=1;
    medit_monster_anatomy_menu(d,which); return;
  }
  if (OLC_MODE(d)>=MEDIT_MONSTER_SENSE_EDIT && OLC_MODE(d)<=MEDIT_MONSTER_SENSE_EDIT+25) {
    int which=OLC_MODE(d)-MEDIT_MONSTER_SENSE_EDIT, number,limit;
    char field[32],value[32],extra[2]; bool range=which==1 || which==2 || which==7 || which==9 || which==10 || which==11 || which==15 || which==17 || which>=22;
    const char *name=range ? "range" : (which==6 || which==8 || which==14 || which==20) ? "dc" : which==13 ? "animal" : which==16 ? "pool" : "enabled";
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,2); return; }
    if (which==21) {
      struct char_data *mob=OLC_MOB(d); int value,used=0; char key[32];
      if (sscanf(arg,"%31s %d %n",key,&value,&used)!=2 || arg[used] || value<1) {
        write_to_output(d,"Enter a valid field and number: "); return;
      }
      if (!strcasecmp(key,"vnum") && real_mobile(value)!=NOBODY) mob->monster_summon.vnum=value;
      else if (!strcasecmp(key,"chance") && value<=100) mob->monster_summon.chance=value;
      else if (!strcasecmp(key,"count") && value<=5) mob->monster_summon.count=value;
      else if (!strcasecmp(key,"duration") && value<=100) mob->monster_summon.duration=value;
      else { write_to_output(d,"Invalid field or value: "); return; }
      OLC_VAL(d)=1; medit_monster_sense_menu(d,which); return;
    }
    if (which==16 && !strncasecmp(arg,"slot ",5)) {
      int slot,spell,cost,used=0;
      if (sscanf(arg+5,"%d %d %d %n",&slot,&spell,&cost,&used)!=3 || arg[5+used] ||
          slot<1 || slot>4 || spell<0 || spell>TOP_SPELL_DEFINE ||
          (spell && (cost<1 || cost>100 || !spell_info[spell].name ||
           !(spell_info[spell].targets & (TAR_CHAR_ROOM|TAR_FIGHT_VICT|TAR_FIGHT_SELF|TAR_SELF_ONLY)) ||
           (spell_info[spell].violent && (spell_info[spell].targets & TAR_SELF_ONLY)) || is_spellnum_psionic(spell))) || (!spell && cost))
      { write_to_output(d,"Invalid slot, character-target spell, or cost: "); return; }
      OLC_MOB(d)->monster_magic[slot-1].spell=spell;
      OLC_MOB(d)->monster_magic[slot-1].cost=cost;
      OLC_VAL(d)=1; medit_monster_sense_menu(d,which); return;
    }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 || !*value || strlen(value)>3 || strspn(value,"0123456789")!=strlen(value))
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value); limit=range ? 500 : (which==6 || which==8 || which==14 || which==20 || which==16) ? 100 : which==13 ? 5 : 1;
    if (strcasecmp(field,name) || number>limit)
    { write_to_output(d,"Invalid field or value: "); return; }
    OLC_MOB(d)->monster_senses[which]=number; OLC_VAL(d)=1; medit_monster_sense_menu(d,which); return;
  }
  if (OLC_MODE(d)>=MEDIT_MONSTER_DEFENSE_EDIT && OLC_MODE(d)<=MEDIT_MONSTER_DEFENSE_EDIT+22)
  {
    int which=OLC_MODE(d)-MEDIT_MONSTER_DEFENSE_EDIT, number;
    struct char_data *mob=OLC_MOB(d); char field[32],value[32],extra[2]; long parsed;
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,1); return; }
    if (which==13 && !strncasecmp(arg,"help",4) && isspace((unsigned char)arg[4])) {
      const char *v=arg+5; while (*v && isspace((unsigned char)*v)) v++;
      if (*v && strspn(v,"0123456789")==strlen(v)) { medit_monster_poison_help(d,atoi(v)); return; }
    }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 || !*value ||
        strspn(value,"0123456789")!=strlen(value) || strlen(value)>9)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    parsed=strtol(value,NULL,10); number=(int)parsed;
    if (which==0 && !strcasecmp(field,"enabled") && number<=1) mob->monster_amorphous=number;
    else if (which==1 && !strcasecmp(field,"room") && (number==0 || real_room(number)!=NOWHERE)) mob->monster_resurrection_room=number;
    else if (which==2 && !strcasecmp(field,"bonus") && number<=100) mob->monster_channel_resistance=number;
    else if (which==3 && !strcasecmp(field,"amount") && number<=100) mob->monster_dr_amount=number;
    else if (which==3 && !strcasecmp(field,"bypass") && number<=11) mob->monster_dr_bypass=number;
    else if (which==4 && !strcasecmp(field,"amount") && number<=100) mob->monster_fast_healing=number;
    else if (which==5 && !strcasecmp(field,"enabled") && number<=1) mob->monster_ferocity=number;
    else if (which==6 && !strcasecmp(field,"chance") && number<=100) mob->monster_fortification=number;
    else if (which==7 && !strcasecmp(field,"toggle") && number>=1 && number<=9) mob->monster_immunities^=(1<<(number-1));
    else if (which==8 && !strcasecmp(field,"enabled") && number<=1) mob->monster_incorporeal=number;
    else if (which==9 && !strcasecmp(field,"enabled") && number<=1) mob->monster_light_blindness=number;
    else if (which==10 && !strcasecmp(field,"enabled") && number<=1) mob->monster_light_sensitivity=number;
    else if (which==11 && !strcasecmp(field,"enabled") && number<=1) mob->monster_natural_invisibility=number;
    else if (which==12 && !strcasecmp(field,"enabled") && number<=1) mob->monster_negative_affinity=number;
    else if (which==13 && !strcasecmp(field,"type") && number<=POISON_TYPE_END-POISON_TYPE_START+1) mob->monster_poisonous_blood.type=number;
    else if (which==13 && !strcasecmp(field,"chance") && number<=100) mob->monster_poisonous_blood.chance=number;
    else if (which==13 && !strcasecmp(field,"save") && number<=4) mob->monster_poisonous_blood.save=number;
    else if (which==13 && !strcasecmp(field,"dc") && number>=1 && number<=100) mob->monster_poisonous_blood.dc=number;
    else if (which==14 && !strcasecmp(field,"enabled") && number<=1) mob->monster_psychic_resilience=number;
    else if (which==15 && !strcasecmp(field,"amount") && number<=100) mob->monster_regeneration=number;
    else if (which==15 && !strcasecmp(field,"bypass") && number<=31) mob->monster_regen_bypass=number;
    else if ((which==16 || which==21) && number<=100 &&
             (!strcasecmp(field,"fire") || !strcasecmp(field,"cold") || !strcasecmp(field,"acid") || !strcasecmp(field,"electric") || !strcasecmp(field,"sonic"))) {
      int t=!strcasecmp(field,"fire") ? DAM_FIRE : !strcasecmp(field,"cold") ? DAM_COLD : !strcasecmp(field,"acid") ? DAM_ACID : !strcasecmp(field,"electric") ? DAM_ELECTRIC : DAM_SOUND;
      int v=which==16 ? number : -number; GET_RESISTANCES(mob,t)=GET_REAL_RESISTANCES(mob,t)=v;
    }
    else if (which==17 && !strcasecmp(field,"enabled") && number<=1) mob->monster_rock_catching=number;
    else if (which==18 && !strcasecmp(field,"amount") && number<=100) mob->monster_spell_resistance=number;
    else if (which==19 && !strcasecmp(field,"types") && number<=7) { mob->monster_split_types=number; if (!mob->monster_split_min_hp) mob->monster_split_min_hp=10; }
    else if (which==19 && !strcasecmp(field,"hp") && number>=2 && number<=10000) mob->monster_split_min_hp=number;
    else if (which==20 && !strcasecmp(field,"enabled") && number<=1) mob->monster_sunlight_powerless=number;
    else if (which==22 && !strcasecmp(field,"enabled") && number<=1) mob->monster_water_dependency=number;
    else { write_to_output(d,"Invalid field or value (room must exist): "); return; }
    if (which==13 && mob->monster_poisonous_blood.type) {
      if (!mob->monster_poisonous_blood.dc) mob->monster_poisonous_blood.dc=10;
      if (!mob->monster_poisonous_blood.chance && !strcasecmp(field,"type")) mob->monster_poisonous_blood.chance=100;
    }
    OLC_VAL(d)=1; medit_monster_defense_menu(d,which); return;
  }
  if (OLC_MODE(d)>=MEDIT_MONSTER_ROCK_TRAMPLE_EDIT && OLC_MODE(d)<=MEDIT_MONSTER_ROCK_TRAMPLE_EDIT+6)
  {
    int which=OLC_MODE(d)-MEDIT_MONSTER_ROCK_TRAMPLE_EDIT,number;
    struct char_data *mob=OLC_MOB(d); char field[32],value[32],extra[2];
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 || !*value ||
        strspn(value,"0123456789")!=strlen(value) || strlen(value)>3)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value);
    if (!strcasecmp(field,"chance") && number<=100) mob->monster_special[which].chance=number;
    else if (!strcasecmp(field,"die") && number>=1 && number<=100) mob->monster_special[which].die=number;
    else if (which && !strcasecmp(field,"dc") && number>=1 && number<=100) mob->monster_special[which].dc=number;
    else if (!strcasecmp(field,"recharge") && number>=1 && number<=100) mob->monster_special[which].recharge=number;
    else { write_to_output(d,"Invalid field or value: "); return; }
    if (!mob->monster_special[which].die) mob->monster_special[which].die=1;
    if (!mob->monster_special[which].dc) mob->monster_special[which].dc=10;
    if (!mob->monster_special[which].recharge) mob->monster_special[which].recharge=1;
    OLC_VAL(d)=1; medit_monster_rock_trample_menu(d,which); return;
  }
  if (OLC_MODE(d)>=MEDIT_MONSTER_MOVES_EDIT && OLC_MODE(d)<=MEDIT_MONSTER_MOVES_EDIT+3)
  {
    int index=27+OLC_MODE(d)-MEDIT_MONSTER_MOVES_EDIT,number;
    struct char_data *mob=OLC_MOB(d); char field[32],value[32],extra[2];
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 || !*value || strspn(value,"0123456789")!=strlen(value) || strlen(value)>3)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value);
    if (index<=28 && !strcasecmp(field,"chance") && number<=100) mob->monster_displace[index-27].chance=number;
    else if (index<=28 && !strcasecmp(field,"feet") && number>=1 && number<=100) mob->monster_displace[index-27].feet=number;
    else if (index==29 && !strcasecmp(field,"attacks") && number<=4) mob->monster_rake_count=number;
    else if (index==29 && !strcasecmp(field,"die") && number<=100) mob->monster_rake_die=number;
    else if (index==30 && !strcasecmp(field,"die") && number<=100) mob->monster_rend_die=number;
    else { write_to_output(d,"Invalid field or value: "); return; }
    if (index<=28 && !mob->monster_displace[index-27].feet) mob->monster_displace[index-27].feet=5;
    OLC_VAL(d)=1; medit_monster_moves_menu(d,index); return;
  }
  if (OLC_MODE(d)>=MEDIT_MONSTER_CHARGE_EDIT && OLC_MODE(d)<=MEDIT_MONSTER_CHARGE_EDIT+2)
  {
    struct char_data *mob=OLC_MOB(d);
    int index=24+OLC_MODE(d)-MEDIT_MONSTER_CHARGE_EDIT, number;
    char field[32],value[32],extra[2];
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 || !*value ||
        strspn(value,"0123456789")!=strlen(value) || strlen(value)>3)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value);
    if (index==24 && !strcasecmp(field,"enabled") && number<=1) mob->monster_pounce=number;
    else if (index==25 && !strcasecmp(field,"bonus") && number<=100) mob->monster_powerful_blows=number;
    else if (index==26 && !strcasecmp(field,"die") && number<=100) mob->monster_powerful_charge_die=number;
    else { write_to_output(d,"Invalid field or value: "); return; }
    OLC_VAL(d)=1; medit_monster_charge_menu(d,index); return;
  }
  if (OLC_MODE(d)==MEDIT_MONSTER_POISON_EDIT)
  {
    struct char_data *mob=OLC_MOB(d);
    char field[32],value[32],extra[2]; int number;
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (!strncasecmp(arg,"help",4) && (!arg[4] || isspace((unsigned char)arg[4])))
    {
      if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 ||
          !*value || strspn(value,"0123456789")!=strlen(value) || strlen(value)>3)
        medit_monster_poison_help(d,0);
      else
        medit_monster_poison_help(d,atoi(value));
      return;
    }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 || !*value ||
        strspn(value,"0123456789")!=strlen(value) || strlen(value)>3)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value);
    if (!strcasecmp(field,"type") && number<=POISON_TYPE_END-POISON_TYPE_START+1) mob->monster_poison.type=number;
    else if (!strcasecmp(field,"delivery") && number>=1 && number<=2) mob->monster_poison.delivery=number;
    else if (!strcasecmp(field,"chance") && number<=100) mob->monster_poison.chance=number;
    else if (!strcasecmp(field,"save") && number<=4) mob->monster_poison.save=number;
    else if (!strcasecmp(field,"dc") && number>=1 && number<=100) mob->monster_poison.dc=number;
    else { write_to_output(d,"Invalid field or value: "); return; }
    if (!mob->monster_poison.delivery) mob->monster_poison.delivery=2;
    if (!mob->monster_poison.dc) mob->monster_poison.dc=10;
    OLC_VAL(d)=1; medit_monster_poison_menu(d); return;
  }
  if (OLC_MODE(d)==MEDIT_MONSTER_NATURAL_EDIT || OLC_MODE(d)==MEDIT_MONSTER_PARALYSIS_EDIT)
  {
    bool paralysis=OLC_MODE(d)==MEDIT_MONSTER_PARALYSIS_EDIT;
    struct char_data *mob=OLC_MOB(d);
    char field[32],value[32],extra[2]; int number;
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 || !*value ||
        strspn(value,"0123456789")!=strlen(value) || strlen(value)>3)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value);
    if (!paralysis && !strcasecmp(field,"bite") && number<=4) mob->monster_natural.bite=number;
    else if (!paralysis && !strcasecmp(field,"claw") && number<=4) mob->monster_natural.claw=number;
    else if (!paralysis && !strcasecmp(field,"gore") && number<=4) mob->monster_natural.gore=number;
    else if (paralysis && !strcasecmp(field,"chance") && number<=100) mob->monster_paralysis.chance=number;
    else if (paralysis && !strcasecmp(field,"dc") && number>=1 && number<=100) mob->monster_paralysis.dc=number;
    else if (paralysis && !strcasecmp(field,"duration") && number>=1 && number<=100) mob->monster_paralysis.duration=number;
    else if (paralysis && !strcasecmp(field,"recharge") && number>=1 && number<=100) mob->monster_paralysis.recharge=number;
    else { write_to_output(d,"Invalid field or value: "); return; }
    if (paralysis) {
      if (!mob->monster_paralysis.dc) mob->monster_paralysis.dc=10;
      if (!mob->monster_paralysis.duration) mob->monster_paralysis.duration=1;
      if (!mob->monster_paralysis.recharge) mob->monster_paralysis.recharge=5;
    }
    OLC_VAL(d)=1; medit_monster_two_menu(d,paralysis); return;
  }
  if (OLC_MODE(d)>=MEDIT_MONSTER_NEW_FOUR_EDIT && OLC_MODE(d)<=MEDIT_MONSTER_NEW_FOUR_EDIT+3)
  {
    int index=17 + OLC_MODE(d) - MEDIT_MONSTER_NEW_FOUR_EDIT, number;
    char field[32], value[32], extra[2];
    struct char_data *mob=OLC_MOB(d);
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 || !*value ||
        strspn(value,"0123456789")!=strlen(value) || strlen(value)>3)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value);
    if (index==17 && !strcasecmp(field,"chance") && number<=100) mob->monster_gaze.chance=number;
    else if (index==17 && !strcasecmp(field,"dc") && number>=1 && number<=100) mob->monster_gaze.dc=number;
    else if (index==17 && !strcasecmp(field,"duration") && number>=1 && number<=100) mob->monster_gaze.duration=number;
    else if (index==18 && !strcasecmp(field,"chance") && number<=100) mob->monster_grab_chance=number;
    else if (index==19 && !strcasecmp(field,"die") && number<=100) mob->monster_heat_die=number;
    else if (index==20 && !strcasecmp(field,"enabled") && number<=1) mob->monster_multiweapon_mastery=number;
    else { write_to_output(d,"Invalid field or value: "); return; }
    if (!mob->monster_gaze.dc) mob->monster_gaze.dc=10;
    if (!mob->monster_gaze.duration) mob->monster_gaze.duration=1;
    OLC_VAL(d)=1; medit_monster_four_menu(d,index); return;
  }
  if (OLC_MODE(d)>=MEDIT_MONSTER_ENGULF_EDIT && OLC_MODE(d)<=MEDIT_MONSTER_SWALLOW_EDIT)
  {
    char field[32],value[32],extra[2]; int number;
    int which=OLC_MODE(d)==MEDIT_MONSTER_ENGULF_EDIT ? 0 : OLC_MODE(d)==MEDIT_MONSTER_FAST_SWALLOW_EDIT ? 2 : 3;
    struct char_data *mob=OLC_MOB(d);
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 ||
        strspn(value,"0123456789")!=strlen(value) || strlen(value)>4)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value);
    if (!strcasecmp(field,"chance") && number<=100) mob->monster_restriction[which].chance=number;
    else if (which==0 && !strcasecmp(field,"dc") && number>=1 && number<=100) mob->monster_restriction[which].dc=number;
    else if (which!=2 && !strcasecmp(field,"die") && number>=1 && number<=100) mob->monster_restriction[which].die=number;
    else { write_to_output(d,"Invalid field or value: "); return; }
    if (!mob->monster_restriction[which].dc) mob->monster_restriction[which].dc=10;
    if (!mob->monster_restriction[which].die) mob->monster_restriction[which].die=1;
    if (!mob->monster_restriction[which].duration) mob->monster_restriction[which].duration=1;
    OLC_VAL(d)=1; medit_monster_contain_menu(d,which); return;
  }
  if (OLC_MODE(d)==MEDIT_MONSTER_ENTRAP_EDIT)
  {
    char field[32],value[32],extra[2]; int number;
    struct char_data *mob=OLC_MOB(d);
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 ||
        strspn(value,"0123456789")!=strlen(value) || strlen(value)>4)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value);
    if (!strcasecmp(field,"chance") && number<=100) mob->monster_restriction[1].chance=number;
    else if (!strcasecmp(field,"dc") && number>=1 && number<=100) mob->monster_restriction[1].dc=number;
    else if (!strcasecmp(field,"duration") && number>=1 && number<=100) mob->monster_restriction[1].duration=number;
    else if (!strcasecmp(field,"hp") && number>=1 && number<=1000) mob->monster_entrap_hp=number;
    else if (!strcasecmp(field,"hardness") && number<=100) mob->monster_entrap_hardness=number;
    else { write_to_output(d,"Invalid field or value: "); return; }
    if (!mob->monster_restriction[1].dc) mob->monster_restriction[1].dc=10;
    if (!mob->monster_restriction[1].die) mob->monster_restriction[1].die=1;
    if (!mob->monster_restriction[1].duration) mob->monster_restriction[1].duration=1;
    OLC_VAL(d)=1; medit_monster_entrap_menu(d); return;
  }
  if (OLC_MODE(d)==MEDIT_MONSTER_ENERGY_EDIT)
  {
    char field[32], value[32], extra[2]; int number;
    struct char_data *mob=OLC_MOB(d);
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 ||
        strspn(value,"0123456789")!=strlen(value) || strlen(value)>3)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value);
    if (!strcasecmp(field,"levels") && number<=20) mob->monster_energy_drain.levels=number;
    else if (!strcasecmp(field,"dc") && number>=1 && number<=100) mob->monster_energy_drain.dc=number;
    else { write_to_output(d,"Invalid field or value: "); return; }
    if (!mob->monster_energy_drain.dc) mob->monster_energy_drain.dc=10;
    OLC_VAL(d)=1; medit_monster_energy_menu(d); return;
  }
  if (OLC_MODE(d)>=MEDIT_MONSTER_DISTRACTION_EDIT && OLC_MODE(d)<=MEDIT_MONSTER_FEAR_RAY_EDIT)
  {
    int index=OLC_MODE(d)==MEDIT_MONSTER_DISTRACTION_EDIT ? 10 :
              OLC_MODE(d)==MEDIT_MONSTER_FEAR_EDIT ? 15 : 16;
    int which=index==16, number;
    char field[32], value[32], extra[2];
    struct char_data *mob=OLC_MOB(d);
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (sscanf(arg,"%31s %31s %1s",field,value,extra)!=2 ||
        strspn(value,"0123456789")!=strlen(value) || strlen(value)>3)
    { write_to_output(d,"Enter a valid field and number, or Q: "); return; }
    number=atoi(value);
    if (index==10 && !strcasecmp(field,"dc") && number<=100) mob->monster_distraction_dc=number;
    else if (index!=10 && !strcasecmp(field,"type") && number<=(which ? 2 : 1)) mob->monster_fear[which].type=number;
    else if (index!=10 && !strcasecmp(field,"chance") && number<=100) mob->monster_fear[which].chance=number;
    else if (index!=10 && !strcasecmp(field,"dc") && number>=1 && number<=100) mob->monster_fear[which].dc=number;
    else if (index!=10 && !strcasecmp(field,"duration") && number>=1 && number<=100) mob->monster_fear[which].duration=number;
    else if (index!=10 && !strcasecmp(field,"recharge") && number>=1 && number<=100) mob->monster_fear[which].recharge=number;
    else { write_to_output(d,"Invalid field or value: "); return; }
    if (index!=10) {
      if (!mob->monster_fear[which].dc) mob->monster_fear[which].dc=10;
      if (!mob->monster_fear[which].duration) mob->monster_fear[which].duration=1;
      if (!mob->monster_fear[which].recharge) mob->monster_fear[which].recharge=1;
    }
    OLC_VAL(d)=1; medit_monster_fear_menu(d,index); return;
  }
  if (OLC_MODE(d) >= MEDIT_MONSTER_RAGE_EDIT && OLC_MODE(d) <= MEDIT_MONSTER_DISEASE_EDIT)
  {
    int index = OLC_MODE(d) == MEDIT_MONSTER_DISEASE_EDIT ? 9 : OLC_MODE(d) == MEDIT_MONSTER_CONSTRICT_EDIT ? 7 : OLC_MODE(d) == MEDIT_MONSTER_CURSE_EDIT ? 8 : 4 + OLC_MODE(d) - MEDIT_MONSTER_RAGE_EDIT, number;
    char field[32], value[32], extra[2];
    struct char_data *mob = OLC_MOB(d);
    if (!strcasecmp(arg, "q")) { medit_monster_reference_menu(d, 0); return; }
    if (sscanf(arg, "%31s %31s %1s", field, value, extra) != 2 ||
        strspn(value, "0123456789") != strlen(value) || strlen(value) > 3)
    { write_to_output(d, "Enter a valid field and number, or Q: "); return; }
    number = atoi(value);
    if (index == 4 && !strcasecmp(field, "enabled") && number <= 1) mob->monster_blood_rage = number;
    else if (index == 5 && !strcasecmp(field, "type") && number <= 5) mob->monster_breath.type = number;
    else if (index == 5 && !strcasecmp(field, "chance") && number <= 100) mob->monster_breath.chance = number;
    else if (index == 5 && !strcasecmp(field, "recharge") && number >= 1 && number <= 100) mob->monster_breath.recharge = number;
    else if (index == 6 && !strcasecmp(field, "dice") && number <= 100) mob->monster_burn.die = number;
    else if (index == 6 && !strcasecmp(field, "dc") && number >= 1 && number <= 100) mob->monster_burn.dc = number;
    else if (index == 7 && !strcasecmp(field, "dice") && number <= 100) mob->monster_constrict_die = number;
    else if (index == 8 && !strcasecmp(field, "chance") && number <= 100) mob->monster_curse.chance = number;
    else if (index == 8 && !strcasecmp(field, "dc") && number >= 1 && number <= 100) mob->monster_curse.dc = number;
    else if (index == 9 && !strcasecmp(field, "type") && number <= NUM_MONSTER_DISEASES) mob->monster_disease.type = number;
    else if (index == 9 && !strcasecmp(field, "chance") && number <= 100) mob->monster_disease.chance = number;
    else if (index == 9 && !strcasecmp(field, "dc") && number >= 1 && number <= 100) mob->monster_disease.dc = number;
    else { write_to_output(d, "Invalid field or value: "); return; }
    if (index == 9 && !strcasecmp(field, "type") && number > 0)
    {
      static const int disease_dcs[] = { 0, 16, 16, 12, 12, 15, 13, 14, 17, 18, 14, 12, 16, 14 };
      mob->monster_disease.dc = disease_dcs[number];
    }
    if (index == 9 && !mob->monster_disease.dc) mob->monster_disease.dc = 10;
    if (index == 8 && !mob->monster_curse.dc) mob->monster_curse.dc = 10;
    if (index == 5 && !mob->monster_breath.recharge) mob->monster_breath.recharge = 1;
    if (index == 6 && !mob->monster_burn.dc) mob->monster_burn.dc = 10;
    OLC_VAL(d) = 1; medit_monster_new_offense_menu(d, index); return;
  }
  if (OLC_MODE(d) == MEDIT_MONSTER_ATTACH_EDIT || OLC_MODE(d) == MEDIT_MONSTER_BLOOD_EDIT)
  {
    bool attach = OLC_MODE(d) == MEDIT_MONSTER_ATTACH_EDIT;
    char field[32], value[32], extra[2];
    int number;
    struct char_data *mob = OLC_MOB(d);
    if (!strcasecmp(arg, "q")) { medit_monster_reference_menu(d, 0); return; }
    if (sscanf(arg, "%31s %31s %1s", field, value, extra) != 2 ||
        strspn(value, "0123456789") != strlen(value) || strlen(value) > 3)
    { write_to_output(d, "Enter a valid field and number, or Q: "); return; }
    number = atoi(value);
    if (attach && !strcasecmp(field, "chance") && number <= 100) mob->monster_attach_chance = number;
    else if (!attach && !strcasecmp(field, "dice") && number <= 100)
    {
      mob->monster_blood_drain.dice = number ? 1 : 0;
      mob->monster_blood_drain.sides = number;
    }
    else { write_to_output(d, "Invalid field or value: "); return; }
    OLC_VAL(d) = 1;
    if (attach) medit_monster_attach_menu(d); else medit_monster_blood_menu(d);
    return;
  }
  if (OLC_MODE(d) == MEDIT_MONSTER_BLEED_EDIT)
  {
    char field[32], value[32], extra[2];
    int number;
    struct char_data *mob = OLC_MOB(d);
    if (!strcasecmp(arg, "q")) { medit_monster_reference_menu(d, 0); return; }
    if (sscanf(arg, "%31s %31s %1s", field, value, extra) != 2 ||
        strspn(value, "0123456789") != strlen(value) || strlen(value) > 3)
    { write_to_output(d, "Enter a valid field and number, or Q: "); return; }
    number = atoi(value);
    if (!strcasecmp(field, "chance") && number <= 100) mob->monster_bleed.chance = number;
    else if (!strcasecmp(field, "dice") && number >= 1 && number <= 100) mob->monster_bleed.sides = number;
    else { write_to_output(d, "Invalid field or value: "); return; }
    mob->monster_bleed.dice = 1;
    if (!mob->monster_bleed.sides) mob->monster_bleed.sides = 1;
    OLC_VAL(d) = 1;
    medit_monster_bleed_menu(d);
    return;
  }
  if (OLC_MODE(d) == MEDIT_MONSTER_DAMAGE_EDIT)
  {
    char field[32], value[32], extra[2];
    int number;
    struct char_data *mob = OLC_MOB(d);
    if (!strcasecmp(arg, "q")) { medit_monster_reference_menu(d, 0); return; }
    if (sscanf(arg, "%31s %31s %1s", field, value, extra) != 2)
    { write_to_output(d, "Enter a field and value, or Q: "); return; }
    if (!strcasecmp(field, "type") && (!strcasecmp(value, "damage") || !strcasecmp(value, "drain")))
      mob->monster_ability_damage.drain = !strcasecmp(value, "drain");
    else if (strspn(value, "0123456789") == strlen(value) && strlen(value) <= 3)
    {
      number = atoi(value);
      if (!strcasecmp(field, "ability") && number <= 6) mob->monster_ability_damage.ability = number;
      else if (!strcasecmp(field, "chance") && number <= 100) mob->monster_ability_damage.chance = number;
      else if (!strcasecmp(field, "die") && number >= 1 && number <= 100) mob->monster_ability_damage.die = number;
      else if (!strcasecmp(field, "save") && number <= 4) mob->monster_ability_damage.save = number;
      else if (!strcasecmp(field, "dc") && number >= 1 && number <= 100) mob->monster_ability_damage.dc = number;
      else { write_to_output(d, "Invalid field or value: "); return; }
    }
    else { write_to_output(d, "Invalid field or value: "); return; }
    if (!mob->monster_ability_damage.die) mob->monster_ability_damage.die = 1;
    if (!mob->monster_ability_damage.dc) mob->monster_ability_damage.dc = 10;
    OLC_VAL(d) = 1;
    medit_monster_damage_menu(d);
    return;
  }
  if (OLC_MODE(d) == MEDIT_MONSTER_REFERENCE)
  {
    if (!strcasecmp(arg, "q") || !strcmp(arg, "0")) { medit_disp_menu(d); return; }
    if (strlen(arg) == 1 && *arg >= '1' && *arg <= '4')
      medit_monster_reference_menu(d, *arg - '1');
    else write_to_output(d, "Choose 1-4 or Q: ");
    return;
  }
  if (!strcasecmp(arg, "q") || !strcmp(arg, "0")) { medit_monster_reference_menu(d, -1); return; }
  if (category==3) {
    for (n=0;n<9;n++) if ((*arg && strspn(arg,"0123456789")==strlen(arg) && atoi(arg)==(int)n+1) || !strcasecmp(arg,monster_reference_3[n].name))
    { medit_monster_anatomy_menu(d,monster_anatomy_menu_indices[n]); return; }
  }
  if (category==2) {
    for (n=0;n<22;n++) if ((*arg && strspn(arg,"0123456789")==strlen(arg) && atoi(arg)==(int)n+1) || !strcasecmp(arg,monster_reference_2[n].name))
    { medit_monster_sense_menu(d,medit_sense_storage_index(n)); return; }
  }
  if (category==1) {
    for (n=0;n<23;n++) if ((*arg && strspn(arg,"0123456789")==strlen(arg) && atoi(arg)==(int)n+1) || !strcasecmp(arg,monster_reference_1[n].name))
    { medit_monster_defense_menu(d,(int)n); return; }
  }
  if (category==0 && (!strcmp(arg,"41") || !strcasecmp(arg,"petrify"))) { medit_monster_petrify_menu(d); return; }
  if (category==0 && (!strcmp(arg,"32") || !strcasecmp(arg,"rock throwing"))) { medit_monster_rock_trample_menu(d,0); return; }
  if (category==0 && (!strcmp(arg,"36") || !strcasecmp(arg,"trample"))) { medit_monster_rock_trample_menu(d,1); return; }
  if (category==0 && (!strcmp(arg,"33") || !strcasecmp(arg,"smother"))) { medit_monster_rock_trample_menu(d,2); return; }
  if (category==0 && (!strcmp(arg,"34") || !strcasecmp(arg,"strangle"))) { medit_monster_rock_trample_menu(d,3); return; }
  if (category==0 && (!strcmp(arg,"37") || !strcasecmp(arg,"trip"))) { medit_monster_rock_trample_menu(d,4); return; }
  if (category==0 && (!strcmp(arg,"39") || !strcasecmp(arg,"web"))) { medit_monster_rock_trample_menu(d,5); return; }
  if (category==0 && (!strcmp(arg,"40") || !strcasecmp(arg,"whirlwind"))) { medit_monster_rock_trample_menu(d,6); return; }
  if (category==0 && (!strcmp(arg,"28") || !strcasecmp(arg,"pull"))) { medit_monster_moves_menu(d,27); return; }
  if (category==0 && (!strcmp(arg,"29") || !strcasecmp(arg,"push"))) { medit_monster_moves_menu(d,28); return; }
  if (category==0 && (!strcmp(arg,"30") || !strcasecmp(arg,"rake"))) { medit_monster_moves_menu(d,29); return; }
  if (category==0 && (!strcmp(arg,"31") || !strcasecmp(arg,"rend"))) { medit_monster_moves_menu(d,30); return; }
  if (category==0 && (!strcmp(arg,"25") || !strcasecmp(arg,"pounce")))
  { medit_monster_charge_menu(d,24); return; }
  if (category==0 && (!strcmp(arg,"26") || !strcasecmp(arg,"powerful blows")))
  { medit_monster_charge_menu(d,25); return; }
  if (category==0 && (!strcmp(arg,"27") || !strcasecmp(arg,"powerful charge")))
  { medit_monster_charge_menu(d,26); return; }
  if (category==0 && (!strcmp(arg,"24") || !strcasecmp(arg,"poison")))
  { medit_monster_poison_menu(d); return; }
  if (category==0 && (!strcmp(arg,"22") || !strcasecmp(arg,"natural attacks")))
  { medit_monster_two_menu(d,FALSE); return; }
  if (category==0 && (!strcmp(arg,"23") || !strcasecmp(arg,"paralysis")))
  { medit_monster_two_menu(d,TRUE); return; }
  if (category==0 && ((!strcmp(arg,"18") || !strcasecmp(arg,"gaze")) ||
      (!strcmp(arg,"19") || !strcasecmp(arg,"grab")) || (!strcmp(arg,"20") || !strcasecmp(arg,"heat")) ||
      (!strcmp(arg,"21") || !strcasecmp(arg,"multiweapon mastery"))))
  {
    int index=(!strcmp(arg,"18") || !strcasecmp(arg,"gaze")) ? 17 :
              (!strcmp(arg,"19") || !strcasecmp(arg,"grab")) ? 18 :
              (!strcmp(arg,"20") || !strcasecmp(arg,"heat")) ? 19 : 20;
    medit_monster_four_menu(d,index); return;
  }
  if (category==0 && (!strcmp(arg,"13") || !strcasecmp(arg,"engulf")))
  { medit_monster_contain_menu(d,0); return; }
  if (category==0 && (!strcmp(arg,"15") || !strcasecmp(arg,"fast swallow")))
  { medit_monster_contain_menu(d,2); return; }
  if (category==0 && (!strcmp(arg,"35") || !strcasecmp(arg,"swallow whole")))
  { medit_monster_contain_menu(d,3); return; }
  if (category==0 && (!strcmp(arg,"14") || !strcasecmp(arg,"entrap")))
  { medit_monster_entrap_menu(d); return; }
  if (category==0 && (!strcmp(arg,"12") || !strcasecmp(arg,"energy drain")))
  { medit_monster_energy_menu(d); return; }
  if (category==0 && (!strcmp(arg,"11") || !strcasecmp(arg,"distraction")))
  { medit_monster_fear_menu(d,10); return; }
  if (category==0 && (!strcmp(arg,"16") || !strcasecmp(arg,"fear")))
  { medit_monster_fear_menu(d,15); return; }
  if (category==0 && (!strcmp(arg,"17") || !strcasecmp(arg,"fear cone and ray")))
  { medit_monster_fear_menu(d,16); return; }
  if (category == 0 && (!strcmp(arg, "10") || !strcasecmp(arg, "disease")))
  { medit_monster_new_offense_menu(d, 9); return; }
  if (category == 0 && (!strcmp(arg, "8") || !strcasecmp(arg, "constrict")))
  { medit_monster_new_offense_menu(d, 7); return; }
  if (category == 0 && (!strcmp(arg, "9") || !strcasecmp(arg, "curse")))
  { medit_monster_new_offense_menu(d, 8); return; }
  if (category == 0 && (!strcmp(arg, "5") || !strcasecmp(arg, "blood rage")))
  { medit_monster_new_offense_menu(d, 4); return; }
  if (category == 0 && (!strcmp(arg, "6") || !strcasecmp(arg, "breath weapon")))
  { medit_monster_new_offense_menu(d, 5); return; }
  if (category == 0 && (!strcmp(arg, "7") || !strcasecmp(arg, "burn")))
  { medit_monster_new_offense_menu(d, 6); return; }
  if (category == 0 && (!strcmp(arg, "2") || !strcasecmp(arg, "attach")))
  { medit_monster_attach_menu(d); return; }
  if (category == 0 && (!strcmp(arg, "4") || !strcasecmp(arg, "blood drain")))
  { medit_monster_blood_menu(d); return; }
  if (category == 0 && (!strcmp(arg, "3") || !strcasecmp(arg, "bleed")))
  { medit_monster_bleed_menu(d); return; }
  if (category == 0 && (!strcmp(arg, "1") || !strcasecmp(arg, "ability damage and drain")))
  { medit_monster_damage_menu(d); return; }
  if (!strncasecmp(arg, "delete", 6) && (!arg[6] || isspace((unsigned char)arg[6])))
  {
    const struct monster_reference_category *cat = &monster_reference_categories[category];
    char number[4], extra;
    size_t choice;
    if (sscanf(arg + 6, " %3[0-9] %c", number, &extra) != 1 ||
        (choice = (size_t)atoi(number)) == 0 || choice > cat->count)
    {
      write_to_output(d, "Enter delete followed by a valid ability number: ");
      return;
    }
    if (!medit_monster_ability_is_set(d, category, choice - 1))
    {
      write_to_output(d, "That ability has no setting to clear in this menu: ");
      return;
    }
    if (category==3 && choice<=9) {
      OLC_MOB(d)->monster_anatomy[monster_anatomy_menu_indices[choice-1]]=0; OLC_VAL(d)=1;
      medit_monster_reference_menu(d,category); write_to_output(d,"\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==2 && choice<=22) {
      OLC_MOB(d)->monster_senses[medit_sense_storage_index(choice-1)]=0;
      if (choice==18) memset(&OLC_MOB(d)->monster_summon,0,sizeof(OLC_MOB(d)->monster_summon));
      if (choice==15) memset(OLC_MOB(d)->monster_magic,0,sizeof(OLC_MOB(d)->monster_magic));
      OLC_VAL(d)=1;
      medit_monster_reference_menu(d,category); write_to_output(d,"\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==1 && choice<=23)
    {
      struct char_data *mob=OLC_MOB(d);
      if (choice==1) mob->monster_amorphous=0;
      else if (choice==2) mob->monster_resurrection_room=0;
      else if (choice==3) mob->monster_channel_resistance=0;
      else if (choice==4) mob->monster_dr_amount=mob->monster_dr_bypass=0;
      else if (choice==5) mob->monster_fast_healing=0;
      else if (choice==6) mob->monster_ferocity=0;
      else if (choice==7) mob->monster_fortification=0;
      else if (choice==8) mob->monster_immunities=0;
      else if (choice==9) mob->monster_incorporeal=0;
      else if (choice==10) mob->monster_light_blindness=0;
      else if (choice==11) mob->monster_light_sensitivity=0;
      else if (choice==12) mob->monster_natural_invisibility=0;
      else if (choice==13) mob->monster_negative_affinity=0;
      else if (choice==14) memset(&mob->monster_poisonous_blood,0,sizeof(mob->monster_poisonous_blood));
      else if (choice==15) mob->monster_psychic_resilience=0;
      else if (choice==16) mob->monster_regeneration=mob->monster_regen_bypass=0;
      else if (choice==17 || choice==22) { int types[]={DAM_FIRE,DAM_COLD,DAM_ACID,DAM_ELECTRIC,DAM_SOUND}, j;
        for (j=0;j<5;j++) if ((choice==17 && GET_RESISTANCES(mob,types[j])>0) || (choice==22 && GET_RESISTANCES(mob,types[j])<0)) GET_RESISTANCES(mob,types[j])=GET_REAL_RESISTANCES(mob,types[j])=0; }
      else if (choice==18) mob->monster_rock_catching=0;
      else if (choice==19) mob->monster_spell_resistance=0;
      else if (choice==20) mob->monster_split_types=mob->monster_split_min_hp=0;
      else if (choice==21) mob->monster_sunlight_powerless=0;
      else mob->monster_water_dependency=0;
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==0 && choice==41) { memset(&OLC_MOB(d)->monster_petrify,0,sizeof(OLC_MOB(d)->monster_petrify)); OLC_VAL(d)=1; medit_monster_reference_menu(d,category); return; }
    if (category==0 && (choice==32 || choice==36 || choice==33 || choice==34 || choice==37 || choice==39 || choice==40))
    {
      int which=choice==32 ? 0 : choice==36 ? 1 : choice==33 ? 2 : choice==34 ? 3 : choice==37 ? 4 : choice==39 ? 5 : 6;
      memset(&OLC_MOB(d)->monster_special[which],0,sizeof(OLC_MOB(d)->monster_special[0]));
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==0 && choice>=28 && choice<=31)
    {
      if (choice<=29) memset(&OLC_MOB(d)->monster_displace[choice-28],0,sizeof(OLC_MOB(d)->monster_displace[0]));
      else if (choice==30) { OLC_MOB(d)->monster_rake_count=0; OLC_MOB(d)->monster_rake_die=0; }
      else OLC_MOB(d)->monster_rend_die=0;
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==0 && choice>=25 && choice<=27)
    {
      if (choice==25) OLC_MOB(d)->monster_pounce=0;
      else if (choice==26) OLC_MOB(d)->monster_powerful_blows=0;
      else OLC_MOB(d)->monster_powerful_charge_die=0;
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==0 && choice==24)
    {
      memset(&OLC_MOB(d)->monster_poison,0,sizeof(OLC_MOB(d)->monster_poison));
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nPoison cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==0 && (choice==22 || choice==23))
    {
      if (choice==22) memset(&OLC_MOB(d)->monster_natural,0,sizeof(OLC_MOB(d)->monster_natural));
      else memset(&OLC_MOB(d)->monster_paralysis,0,sizeof(OLC_MOB(d)->monster_paralysis));
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==0 && choice>=18 && choice<=21)
    {
      if (choice==18) memset(&OLC_MOB(d)->monster_gaze,0,sizeof(OLC_MOB(d)->monster_gaze));
      else if (choice==19) OLC_MOB(d)->monster_grab_chance=0;
      else if (choice==20) OLC_MOB(d)->monster_heat_die=0;
      else OLC_MOB(d)->monster_multiweapon_mastery=0;
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==0 && (choice==13 || choice==15 || choice==35))
    {
      int which=choice==13 ? 0 : choice==15 ? 2 : 3;
      memset(&OLC_MOB(d)->monster_restriction[which],0,sizeof(OLC_MOB(d)->monster_restriction[which]));
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==0 && choice==14)
    {
      memset(&OLC_MOB(d)->monster_restriction[1],0,sizeof(OLC_MOB(d)->monster_restriction[1]));
      OLC_MOB(d)->monster_entrap_hp=OLC_MOB(d)->monster_entrap_hardness=0;
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nEntrap cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==0 && choice==12)
    {
      memset(&OLC_MOB(d)->monster_energy_drain,0,sizeof(OLC_MOB(d)->monster_energy_drain));
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nEnergy Drain cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category==0 && (choice==11 || choice==16 || choice==17))
    {
      if (choice==11) OLC_MOB(d)->monster_distraction_dc=0;
      else memset(&OLC_MOB(d)->monster_fear[choice==17],0,sizeof(OLC_MOB(d)->monster_fear[0]));
      OLC_VAL(d)=1; medit_monster_reference_menu(d,category);
      write_to_output(d,"\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category == 0 && choice == 10)
    {
      memset(&OLC_MOB(d)->monster_disease, 0, sizeof(OLC_MOB(d)->monster_disease));
      OLC_VAL(d) = 1; medit_monster_reference_menu(d, category);
      write_to_output(d, "\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category == 0 && (choice == 8 || choice == 9))
    {
      if (choice == 8) OLC_MOB(d)->monster_constrict_die = 0;
      else memset(&OLC_MOB(d)->monster_curse, 0, sizeof(OLC_MOB(d)->monster_curse));
      OLC_VAL(d) = 1; medit_monster_reference_menu(d, category);
      write_to_output(d, "\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category == 0 && choice >= 5 && choice <= 7)
    {
      if (choice == 5) OLC_MOB(d)->monster_blood_rage = 0;
      else if (choice == 6) memset(&OLC_MOB(d)->monster_breath, 0, sizeof(OLC_MOB(d)->monster_breath));
      else memset(&OLC_MOB(d)->monster_burn, 0, sizeof(OLC_MOB(d)->monster_burn));
      OLC_VAL(d) = 1; medit_monster_reference_menu(d, category);
      write_to_output(d, "\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: "); return;
    }
    if (category == 0 && (choice == 2 || choice == 4))
    {
      if (choice == 2) OLC_MOB(d)->monster_attach_chance = 0;
      else memset(&OLC_MOB(d)->monster_blood_drain, 0, sizeof(OLC_MOB(d)->monster_blood_drain));
      OLC_VAL(d) = 1;
      medit_monster_reference_menu(d, category);
      write_to_output(d, "\r\nAbility cleared. Save the mob to keep this change.\r\nEnter choice: ");
      return;
    }
    if (category == 0 && choice == 3)
    {
      memset(&OLC_MOB(d)->monster_bleed, 0, sizeof(OLC_MOB(d)->monster_bleed));
      OLC_VAL(d) = 1;
      medit_monster_reference_menu(d, category);
      write_to_output(d, "\r\nBleed cleared. Save the mob to keep this change.\r\nEnter choice: ");
      return;
    }
    if (category == 0 && choice == 1)
    {
      memset(&OLC_MOB(d)->monster_ability_damage, 0, sizeof(OLC_MOB(d)->monster_ability_damage));
      OLC_VAL(d) = 1;
      medit_monster_reference_menu(d, category);
      write_to_output(d, "\r\nAbility Damage and Drain cleared. Save the mob to keep this change.\r\nEnter choice: ");
      return;
    }
  }
  if (!strncasecmp(arg, "help", 4) && (!arg[4] || isspace((unsigned char)arg[4])))
  {
    const struct monster_reference_category *cat = &monster_reference_categories[category];
    char *query = arg + 4;
    while (*query && isspace((unsigned char)*query)) query++;
    for (n = 0; n < cat->count; n++)
      if ((!strcasecmp(query, cat->entries[n].name)) ||
          (*query && strspn(query, "0123456789") == strlen(query) && atoi(query) == (int)n + 1))
      {
        write_to_output(d, "\r\n%s: %s\r\n\r\nHelp <number or name>, or Q to go back: ",
                        cat->entries[n].name, cat->entries[n].description);
        return;
      }
    write_to_output(d, "Ability not found. Use help <number or exact name>: ");
    return;
  }
  write_to_output(d, "Use help <number or name>, delete <number>, or Q to go back: ");
}

/* Display main menu. */
static void medit_disp_menu(struct descriptor_data *d)
{
  struct char_data *mob = NULL;
  int i = 0;
  char flags[MAX_STRING_LENGTH] = {'\0'}, flag2[MAX_STRING_LENGTH] = {'\0'},
       flag3[MAX_STRING_LENGTH] = {'\0'}, path[MAX_STRING_LENGTH] = {'\0'},
       buf[MAX_STRING_LENGTH] = {'\0'};
  const char *specname = NULL;

  mob = OLC_MOB(d);
  get_char_colors(d->character);
  clear_screen(d);

  if (PATH_SIZE(mob) == 0)
  {
    strlcpy(path, "No Path Defined", sizeof(path));
  }
  else
  {
    snprintf(path, sizeof(path), "Delay %d Path - ", PATH_RESET(mob));
    for (i = 0; i < PATH_SIZE(mob); i++)
    {
      snprintf(buf, sizeof(buf), "%d ", GET_PATH(mob, i));
      strlcat(path, buf, sizeof(path));
    }
  }

  /* Current spec proc name (from OLC selection if any, else from index) */
  if (GET_MOB_RNUM(mob) != NOBODY)
    specname =
        get_spec_func_name(OLC(d)->specmob ? OLC(d)->specmob : mob_index[GET_MOB_RNUM(mob)].func);
  else
    specname = get_spec_func_name(OLC(d)->specmob);

  write_to_output(d,
                  "-- Mob Number:  [%s%d%s]\r\n"
                  "%s1%s) Sex: %s%-7.7s%s	         %s2%s) Keywords: %s%s\r\n"
                  "%s3%s) S-Desc: %s%s\r\n"
                  "%s4%s) L-Desc:-\r\n%s%s\r\n"
                  "%s5%s) D-Desc:-\r\n%s%s\r\n",

                  cyn, OLC_NUM(d), nrm, grn, nrm, yel, genders[(int)GET_SEX(mob)], nrm, grn, nrm,
                  yel, GET_ALIAS(mob), grn, nrm, yel, GET_SDESC(mob), grn, nrm, yel, GET_LDESC(mob),
                  grn, nrm, yel, GET_DDESC(mob));

  sprintbitarray(MOB_FLAGS(mob), action_bits, AF_ARRAY_MAX, flags);
  sprintbitarray(AFF_FLAGS(mob), affected_bits, AF_ARRAY_MAX, flag2);
  sprintbitarray(AFF2_FLAGS(mob), affected2_bits, AF_ARRAY_MAX, flag3);

  write_to_output(
      d,
      "%s6%s) Position  : %s%s\r\n"
      "%s7%s) Default   : %s%s\r\n"
      "%s8%s) Attack    : %s%s\r\n"
      "%s9%s) Stats Menu...\r\n"
      "%sG%s) Resists   ...\r\n"
      "%sT%s) Monster Abilities...\r\n"
      "%sR%s) Race      : %s%s\r\n"
      "%sD%s) SubRace   : %s%s\r\n"
      "%sE%s) SubRace   : %s%s\r\n"
      "%sF%s) SubRace   : %s%s\r\n"
      "%sC%s) Class     : %s%s\r\n"
      "%sH%s) Feats     : %s%s\r\n"
      "%sN%s) Spells    : %s%s\r\n"
      "%sI%s) Size      : %s%s\r\n"
      "%sJ%s) Walk-In   : %s%s\r\n"
      "%sK%s) Walk-Out  : %s%s\r\n"
      "%sL%s) Echo Menu...\r\n"
      "%sM%s) Set Plot Mob Flags & Settings (Shopkeepers, Questmasters, Etc.)\r\n"
      "%sO%s) Set Random Descriptions (Shopkeepers, Questmasters, Etc.)\r\n"
      //          "%s-%s) Echo Menu : IS ZONE: %d FREQ: %d%% COUNT: %d Echo: %s\r\n"
      "%sA%s) NPC Flags : %s%s\r\n"
      "%sB%s) AFF Flags : %s%s\r\n"
      "%sU%s) AFF2 Flags: %s%s\r\n"
      "%sS%s) Script    : %s%s\r\n"
      "%sV%s) Path Edit : %s%s%s\r\n"
      "%sZ%s) SpecProc  : %s%s\r\n"
      "%sW%s) Copy mob\r\n"
      "%sX%s) Delete mob\r\n"
      "%sQ%s) Quit\r\n"
      "",

      grn, nrm, yel, position_types[(int)GET_POS(mob)], grn, nrm, yel,
      position_types[(int)GET_DEFAULT_POS(mob)], grn, nrm, yel,
      attack_hit_text[(int)GET_ATTACK(mob)].singular, grn, nrm, grn, nrm, grn, nrm, grn, nrm, yel,
      race_family_types[GET_RACE(mob)], grn, nrm, yel, npc_subrace_types[GET_SUBRACE(mob, 0)], grn,
      nrm, yel, npc_subrace_types[GET_SUBRACE(mob, 1)], grn, nrm, yel,
      npc_subrace_types[GET_SUBRACE(mob, 2)], grn, nrm, yel, CLSLIST_NAME(GET_CLASS(mob)), grn, nrm,
      yel, does_mob_have_feats(mob) ? "Set" : "None", grn, nrm, yel,
      does_mob_have_spells(mob) ? "Set" : "None", grn, nrm, yel, size_names[GET_SIZE(mob)], grn,
      nrm, yel, GET_WALKIN(mob) ? GET_WALKIN(mob) : "Default.", grn, nrm, yel,
      GET_WALKOUT(mob) ? GET_WALKOUT(mob) : "Default.", grn, nrm, grn, nrm, grn, nrm,
      //         grn, nrm, ECHO_IS_ZONE(mob), ECHO_FREQ(mob), ECHO_AMOUNT(mob),
      //         (ECHO_ENTRIES(mob)[0] ? ECHO_ENTRIES(mob)[0] : "None."),
      grn, nrm, cyn, flags, grn, nrm, cyn, flag2, grn, nrm, cyn, flag3, grn, nrm, cyn,
      OLC_SCRIPT(d) ? "Set." : "Not Set.", grn, nrm, cyn, path, nrm, grn, nrm, cyn,
      specname ? specname : "None", grn, nrm, grn, nrm, grn, nrm);
  write_to_output(d, "\tCP\tn) Monster Presets...\r\n");
  write_to_output(d, "\r\n\tCclan\tn) Clan number       : %d\r\n"
                     "\tCrank\tn) Minimum clan rank : %d (1 is highest)\r\n"
                     "\tCfavor\tn) Minimum Favor rank: %d\r\n"
                     "\tCdeity\tn) Mob deity         : %s (%d)\r\n"
                     "\tCtemplerank\tn) Temple rank : %s (%d, 1..8; 0 none)\r\nEnter choice : ",
                     OLC_MOB(d)->clan_requirement.clan, OLC_MOB(d)->clan_requirement.rank,
                     OLC_MOB(d)->clan_requirement.favor,
                     OLC_MOB(d)->mob_deity == 0 ? "None" :
                       religion_deity_valid(OLC_MOB(d)->mob_deity) ? deity_list[OLC_MOB(d)->mob_deity].name : "Invalid",
                     OLC_MOB(d)->mob_deity, religion_rank_name(OLC_MOB(d)->mob_temple_rank),
                     OLC_MOB(d)->mob_temple_rank);
  OLC_MODE(d) = MEDIT_MAIN_MENU;
}

/* mobile echoes, dispaly */
static void medit_disp_echo_menu(struct descriptor_data *d)
{
  struct char_data *mob;
  int i = 0;

  mob = OLC_MOB(d);
  get_char_colors(d->character);
  clear_screen(d);

  write_to_output(d, "Mobile Echos:\r\n");
  if (ECHO_COUNT(mob) > 0 && ECHO_ENTRIES(mob))
  {
    // write_to_output(d, "debug: echo count: %d\r\n", ECHO_COUNT(mob));
    for (i = 0; i < ECHO_COUNT(mob); i++)
      if (ECHO_ENTRIES(mob)[i])
        write_to_output(d, "%d) %s\r\n", (i + 1), ECHO_ENTRIES(mob)[i]);
    write_to_output(d, "\r\n");
  }
  else
  {
    write_to_output(d, "-=- NONE -=-\r\n\r\n");
  }

  write_to_output(d,
                  "%sA%s) Add Echo\r\n"
                  "%sD%s) Delete Echo\r\n"
                  "%sE%s) Edit Echo\r\n"
                  "%sF%s) Echo Frequency: %d%%\r\n"
                  "%sT%s) Echo Type: [%s%s%s]\r\n"
                  "%sZ%s) Zone Echo: [%s%s%s]\r\n\r\n"
                  "%sQ%s) Quit to main menu\r\n"
                  "Enter choice : ",
                  grn, nrm, grn, nrm, grn, nrm, grn, nrm, ECHO_FREQ(mob), grn, nrm, cyn,
                  ECHO_SEQUENTIAL(mob) ? "SEQUENTIAL" : "RANDOM", nrm, grn, nrm, cyn,
                  ECHO_IS_ZONE(mob) ? "YES" : "NO", nrm, grn, nrm);

  OLC_MODE(d) = MEDIT_ECHO_MENU;
}

/* Display resistances menu. */
static void medit_disp_resistances_menu(struct descriptor_data *d)
{
  struct char_data *mob;

  mob = OLC_MOB(d);
  get_char_colors(d->character);
  clear_screen(d);

  write_to_output(
      d,
      "-- RESISTANCES -- Mob Number:  %s[%s%d%s]%s\r\n"
      "(%sA%s) Fire:     %s[%s%4d%s]%s   (%sK%s) Bludgeon: %s[%s%4d%s]%s\r\n"
      "(%sB%s) Cold:     %s[%s%4d%s]%s   (%sL%s) Sound:    %s[%s%4d%s]%s\r\n"
      "(%sC%s) Air:      %s[%s%4d%s]%s   (%sM%s) Poison:   %s[%s%4d%s]%s\r\n"
      "(%sD%s) Earth:    %s[%s%4d%s]%s   (%sN%s) Disease:  %s[%s%4d%s]%s\r\n"
      "(%sE%s) Acid:     %s[%s%4d%s]%s   (%sO%s) Negative: %s[%s%4d%s]%s\r\n"
      "(%sF%s) Holy:     %s[%s%4d%s]%s   (%sP%s) Illusion: %s[%s%4d%s]%s\r\n"
      "(%sG%s) Electric: %s[%s%4d%s]%s   (%sR%s) Mental:   %s[%s%4d%s]%s\r\n"
      "(%sH%s) Unholy:   %s[%s%4d%s]%s   (%sS%s) Light:    %s[%s%4d%s]%s\r\n"
      "(%sI%s) Slash:    %s[%s%4d%s]%s   (%sT%s) Energy:   %s[%s%4d%s]%s\r\n"
      "(%sJ%s) Piercing: %s[%s%4d%s]%s   (%sU%s) Water:    %s[%s%4d%s]%s\r\n\r\n",
      cyn, yel, OLC_NUM(d), cyn, nrm, cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 1), cyn, nrm, cyn,
      nrm, cyn, yel, GET_RESISTANCES(mob, 11), cyn, nrm, cyn, nrm, cyn, yel,
      GET_RESISTANCES(mob, 2), cyn, nrm, cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 12), cyn, nrm,
      cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 3), cyn, nrm, cyn, nrm, cyn, yel,
      GET_RESISTANCES(mob, 13), cyn, nrm, cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 4), cyn, nrm,
      cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 14), cyn, nrm, cyn, nrm, cyn, yel,
      GET_RESISTANCES(mob, 5), cyn, nrm, cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 15), cyn, nrm,
      cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 6), cyn, nrm, cyn, nrm, cyn, yel,
      GET_RESISTANCES(mob, 16), cyn, nrm, cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 7), cyn, nrm,
      cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 17), cyn, nrm, cyn, nrm, cyn, yel,
      GET_RESISTANCES(mob, 8), cyn, nrm, cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 18), cyn, nrm,
      cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 9), cyn, nrm, cyn, nrm, cyn, yel,
      GET_RESISTANCES(mob, 19), cyn, nrm, cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 10), cyn, nrm,
      cyn, nrm, cyn, yel, GET_RESISTANCES(mob, 20), cyn, nrm);

  /* Quit to previous menu option */
  write_to_output(d, "(%sQ%s) Quit to main menu\r\nEnter choice : ", cyn, nrm);

  OLC_MODE(d) = MEDIT_RESISTANCES_MENU;
}

/* Display main stats menu. */
static void medit_disp_stats_menu(struct descriptor_data *d)
{
  struct char_data *mob;
  char buf[MAX_STRING_LENGTH] = {'\0'};

  mob = OLC_MOB(d);
  get_char_colors(d->character);
  clear_screen(d);

  /* Color codes have to be used here, for count_color_codes to work */
  snprintf(buf, sizeof(buf), "(range \ty%d\tn to \ty%d\tn)", GET_HIT(mob) + GET_MOVE(mob),
           (GET_HIT(mob) * GET_PSP(mob)) + GET_MOVE(mob));

  /* Top section - standard stats */
  write_to_output(
      d,
      "-- Mob Number:  %s[%s%d%s]%s\r\n"
      "(%s1%s) Level:       %s[%s%4d%s]%s\r\n"
      "(%s2%s) %sAuto Set Stats (*set level/race/class first)%s\r\n\r\n"
      "Hit Points  (xdy+z):        Bare Hand Damage (xdy+z): \r\n"
      "(%s3%s) HP NumDice:  %s[%s%5d%s]%s    (%s6%s) BHD NumDice:  %s[%s%5d%s]%s\r\n"
      "(%s4%s) HP SizeDice: %s[%s%5d%s]%s    (%s7%s) BHD SizeDice: %s[%s%5d%s]%s\r\n"
      "(%s5%s) HP Addition: %s[%s%5d%s]%s    (%s8%s) DamRoll:      %s[%s%5d%s]%s\r\n"
      "%-*s(range %s%d%s to %s%d%s)\r\n\r\n"

      "(%sA%s) Armor Class: %s[%s%4d (%2d) %s]%s   (%sD%s) Hitroll:   %s[%s%5d%s]%s\r\n"
      "(%sB%s) Exp Points:  %s[%s%10ld%s]%s   (%sE%s) Alignment: %s[%s%s%s]%s\r\n"
      "(%sC%s) Gold:        %s[%s%10d%s]%s   (%sR%s) Damage Reduction: %s[%s%d%s]%s\r\n\r\n",
      cyn, yel, OLC_NUM(d), cyn, nrm, cyn, nrm, cyn, yel, GET_LEVEL(mob), cyn, nrm, cyn, nrm, cyn,
      nrm, cyn, nrm, cyn, yel, GET_HIT(mob), cyn, nrm, cyn, nrm, cyn, yel, GET_NDD(mob), cyn, nrm,
      cyn, nrm, cyn, yel, GET_PSP(mob), cyn, nrm, cyn, nrm, cyn, yel, GET_SDD(mob), cyn, nrm, cyn,
      nrm, cyn, yel, GET_MOVE(mob), cyn, nrm, cyn, nrm, cyn, yel, GET_DAMROLL(mob), cyn, nrm,

      count_color_chars(buf) + 28, buf, yel, GET_NDD(mob) + GET_DAMROLL(mob), nrm, yel,
      (GET_NDD(mob) * GET_SDD(mob)) + GET_DAMROLL(mob), nrm,

      cyn, nrm, cyn, yel, GET_AC(mob),
      compute_armor_class(NULL, mob, FALSE, MODE_ARMOR_CLASS_NORMAL), cyn, nrm, cyn, nrm, cyn, yel,
      GET_HITROLL(mob), cyn, nrm, cyn, nrm, cyn, yel, GET_EXP(mob), cyn, nrm, cyn, nrm, cyn, yel,
      get_align_by_num(GET_ALIGNMENT(mob)), cyn, nrm, cyn, nrm, cyn, yel, GET_GOLD(mob), cyn, nrm,
      cyn, nrm, cyn, yel, GET_DR_MOD(mob), cyn, nrm);

  if (CONFIG_MEDIT_ADVANCED)
  {
    /* Bottom section - non-standard stats, togglable in cedit */
    write_to_output(d,
                    "(%sF%s) Str: %s[%s%2d/%3d%s]%s   Saving Throws\r\n"
                    "(%sG%s) Int: %s[%s%3d%s]%s      (%sL%s) Paralysis     %s[%s%3d%s]%s\r\n"
                    "(%sH%s) Wis: %s[%s%3d%s]%s      (%sM%s) Rods/Staves   %s[%s%3d%s]%s\r\n"
                    "(%sI%s) Dex: %s[%s%3d%s]%s      (%sN%s) Petrification %s[%s%3d%s]%s\r\n"
                    "(%sJ%s) Con: %s[%s%3d%s]%s      (%sO%s) Breath        %s[%s%3d%s]%s\r\n"
                    "(%sK%s) Cha: %s[%s%3d%s]%s      (%sP%s) Spells        %s[%s%3d%s]%s\r\n\r\n",
                    cyn, nrm, cyn, yel, GET_STR(mob), GET_ADD(mob), cyn, nrm, cyn, nrm, cyn, yel,
                    GET_INT(mob), cyn, nrm, cyn, nrm, cyn, yel, GET_SAVE(mob, SAVING_FORT), cyn,
                    nrm, cyn, nrm, cyn, yel, GET_WIS(mob), cyn, nrm, cyn, nrm, cyn, yel,
                    GET_SAVE(mob, SAVING_REFL), cyn, nrm, cyn, nrm, cyn, yel, GET_DEX(mob), cyn,
                    nrm, cyn, nrm, cyn, yel, GET_SAVE(mob, SAVING_WILL), cyn, nrm, cyn, nrm, cyn,
                    yel, GET_CON(mob), cyn, nrm, cyn, nrm, cyn, yel, GET_SAVE(mob, SAVING_POISON),
                    cyn, nrm, cyn, nrm, cyn, yel, GET_CHA(mob), cyn, nrm, cyn, nrm, cyn, yel,
                    GET_SAVE(mob, SAVING_DEATH), cyn, nrm);
  }

  /* Quit to previous menu option */
  write_to_output(d, "(%sQ%s) Quit to main menu\r\nEnter choice : ", cyn, nrm);

  OLC_MODE(d) = MEDIT_STATS_MENU;
}

void medit_parse(struct descriptor_data *d, char *arg)
{
  int i = -1, j, k = 0;
  char *oldtext = NULL;
  char t_buf[200];

  if (OLC_MODE(d)==MEDIT_MONSTER_PETRIFY_EDIT) {
    char field[32],extra; int value; struct char_data *mob=OLC_MOB(d);
    if (!strcasecmp(arg,"q")) { medit_monster_reference_menu(d,0); return; }
    if (sscanf(arg,"%31s %d %c",field,&value,&extra)!=2) { write_to_output(d,"Enter a field and value: "); return; }
    if (!strcasecmp(field,"method") && value>=0 && value<=3) mob->monster_petrify.method=value;
    else if (!strcasecmp(field,"chance") && value>=1 && value<=100) mob->monster_petrify.chance=value;
    else if (!strcasecmp(field,"save") && value>=0 && value<=4) mob->monster_petrify.save=value;
    else if (!strcasecmp(field,"dc") && value>=1 && value<=100) mob->monster_petrify.dc=value;
    else { write_to_output(d,"Invalid field or value: "); return; }
    if (mob->monster_petrify.method && !mob->monster_petrify.chance) mob->monster_petrify.chance=100;
    if (mob->monster_petrify.method && !mob->monster_petrify.dc) mob->monster_petrify.dc=10;
    OLC_VAL(d)=1; medit_monster_petrify_menu(d); return;
  }
  if (OLC_MODE(d)==MEDIT_MONSTER_PRESET_CONFIRM) {
    if (!strcasecmp(arg,"y") || !strcasecmp(arg,"yes")) {
      int preset=OLC(d)->monster_preset_pending;
      if (preset>=1 && preset<=NUM_MONSTER_PRESETS) { monster_preset_apply(OLC_MOB(d),preset); OLC_VAL(d)=1; }
      OLC(d)->monster_preset_pending=0; medit_monster_preset_menu(d); return;
    }
    if (!strcasecmp(arg,"n") || !strcasecmp(arg,"no") || !strcasecmp(arg,"q")) {
      OLC(d)->monster_preset_pending=0; medit_monster_preset_menu(d); return;
    }
    write_to_output(d,"Please answer Y or N: "); return;
  }
  if (OLC_MODE(d)==MEDIT_MONSTER_PRESET) {
    int choice; char extra;
    if (!strcasecmp(arg,"q")) { medit_disp_menu(d); return; }
    if (!strcasecmp(arg,"clear")) {
      if (OLC_MOB(d)->monster_preset.id) { monster_preset_clear(OLC_MOB(d)); OLC_VAL(d)=1; }
      medit_monster_preset_menu(d); return;
    }
    if (sscanf(arg,"help %d %c",&choice,&extra)==1 && choice>=1 && choice<=NUM_MONSTER_PRESETS) {
      const struct monster_preset_info *info=&monster_presets[choice-1];
      write_to_output(d,"\r\n%s%s%s\r\n%s\r\n%sSource:%s %s\r\nChoice: ",cyn,info->name,nrm,info->summary,grn,nrm,info->source); return;
    }
    if (sscanf(arg,"%d %c",&choice,&extra)==1 && choice>=1 && choice<=NUM_MONSTER_PRESETS) {
      medit_monster_preset_preview(d,choice); return;
    }
    write_to_output(d,"Choose a preset number, help <number>, clear, or Q: "); return;
  }
  if (OLC_MODE(d) >= MEDIT_MONSTER_REFERENCE && OLC_MODE(d) < MEDIT_MONSTER_ANATOMY_EDIT+13)
  {
    medit_monster_reference_parse(d, arg);
    return;
  }

  if (OLC_MODE(d) > MEDIT_NUMERICAL_RESPONSE)
  {
    i = atoi(arg);
    if (!*arg || (!isdigit(arg[0]) && ((*arg == '-') && !isdigit(arg[1]))))
    {
      write_to_output(d, "Try again : ");
      return;
    }
  }
  else
  { /* String response. */
    if (!genolc_checkstring(d, arg))
      return;
  }
  switch (OLC_MODE(d))
  {
  case MEDIT_SPEC_PROC:
  {
    /* Expecting a number: 0 clears, otherwise select by 1-based index */
    int choice = atoi(arg);
    if (!*arg)
    {
      write_to_output(d, "Enter selection (0 to clear, Q to quit): ");
      return;
    }
    if (*arg == 'q' || *arg == 'Q')
    {
      medit_disp_menu(d);
      return;
    }
    if (choice == 0)
    {
      OLC(d)->specmob = NULL;
      OLC_VAL(d) = 1;
      medit_disp_menu(d);
      return;
    }
    choice--; /* convert to 0-based */
    if (choice < 0 || choice >= get_spec_func_count())
    {
      write_to_output(d, "Invalid selection. Try again: ");
      return;
    }
    OLC(d)->specmob = get_spec_func_by_index(choice);
    OLC_VAL(d) = 1;
    medit_disp_menu(d);
    return;
  }
  case MEDIT_CONFIRM_SAVESTRING:
    /* Ensure mob has MOB_ISNPC set. */
    SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_ISNPC);
    switch (*arg)
    {
    case 'y':
    case 'Y':
      if (!religion_mob_valid(OLC_MOB(d)))
      {
        write_to_output(d, "Invalid religion settings. Faith blockers need a deity; rank blockers need rank 1..8.\r\n");
        medit_disp_menu(d);
        return;
      }
      /* Save the mob in memory and to disk. */
      medit_save_internally(d);
      mudlog(CMP, MAX(LVL_BUILDER, GET_INVIS_LEV(d->character)), TRUE, "OLC: %s edits mob %d",
             GET_NAME(d->character), OLC_NUM(d));
      if (CONFIG_OLC_SAVE)
      {
        medit_save_to_disk(zone_table[real_zone_by_thing(OLC_NUM(d))].number);
        write_to_output(d, "Mobile saved to disk.\r\n");
      }
      else
        write_to_output(d, "Mobile saved to memory.\r\n");
      cleanup_olc(d, CLEANUP_ALL);
      return;
    case 'n':
    case 'N':
      /* If not saving, we must free the script_proto list. We do so by
       * assigning it to the edited mob and letting free_mobile in
       * cleanup_olc handle it. */
      OLC_MOB(d)->proto_script = OLC_SCRIPT(d);
      cleanup_olc(d, CLEANUP_ALL);
      return;
    default:
      write_to_output(d, "Invalid choice!\r\n");
      write_to_output(d, "Do you wish to save your changes? : ");
      return;
    }
    break;

  case MEDIT_MOB_DEITY:
  case MEDIT_TEMPLE_RANK:
    if (!*arg || strspn(arg, "0123456789") != strlen(arg) || strlen(arg) > 3 ||
        atoi(arg) > (OLC_MODE(d) == MEDIT_MOB_DEITY ? NUM_DEITIES - 1 : 8)) {
      write_to_output(d, "Enter a valid number: ");
      return;
    }
    if (OLC_MODE(d) == MEDIT_MOB_DEITY && atoi(arg) != 0 &&
        deity_list[atoi(arg)].pantheon == DEITY_PANTHEON_NONE) {
      write_to_output(d, "That deity ID is not available in this campaign. Enter another: ");
      return;
    }
    if ((OLC_MODE(d) == MEDIT_MOB_DEITY && atoi(arg) == 0 &&
         (MOB_FLAGGED(OLC_MOB(d), MOB_BLOCK_RELIGION) || MOB_FLAGGED(OLC_MOB(d), MOB_BLOCK_TEMPLE_RANK))) ||
        (OLC_MODE(d) == MEDIT_TEMPLE_RANK && atoi(arg) == 0 && MOB_FLAGGED(OLC_MOB(d), MOB_BLOCK_TEMPLE_RANK)))
    {
      write_to_output(d, "Disable the faith blocker flag before clearing its required field: ");
      return;
    }
    if (OLC_MODE(d) == MEDIT_MOB_DEITY) OLC_MOB(d)->mob_deity = atoi(arg);
    else OLC_MOB(d)->mob_temple_rank = atoi(arg);
    OLC_VAL(d) = 1;
    medit_disp_menu(d);
    return;

  case MEDIT_CLAN:
  case MEDIT_CLAN_RANK:
  case MEDIT_CLAN_FAVOR:
    if (!*arg || strspn(arg, "0123456789") != strlen(arg) || strlen(arg) > 5 ||
        atoi(arg) > (OLC_MODE(d) == MEDIT_CLAN ? 65534 : OLC_MODE(d) == MEDIT_CLAN_RANK ? 15 : 5)) {
      write_to_output(d, "Enter a valid value (0 clears the requirement): "); return;
    }
    if (OLC_MODE(d) == MEDIT_CLAN) OLC_MOB(d)->clan_requirement.clan = atoi(arg);
    else if (OLC_MODE(d) == MEDIT_CLAN_RANK) OLC_MOB(d)->clan_requirement.rank = atoi(arg);
    else OLC_MOB(d)->clan_requirement.favor = atoi(arg);
    OLC_VAL(d) = 1;
    medit_disp_menu(d); return;

  case MEDIT_MAIN_MENU:
    if (!strcasecmp(arg, "deity") || !strcasecmp(arg, "templerank")) {
      OLC_MODE(d) = !strcasecmp(arg, "deity") ? MEDIT_MOB_DEITY : MEDIT_TEMPLE_RANK;
      if (OLC_MODE(d) == MEDIT_MOB_DEITY) {
        int deity_id;
        write_to_output(d, "  0) None\r\n");
        for (deity_id = 1; deity_id < NUM_DEITIES; deity_id++)
          if (deity_list[deity_id].pantheon != DEITY_PANTHEON_NONE)
            write_to_output(d, "%3d) %s\r\n", deity_id, deity_list[deity_id].name);
        write_to_output(d, "Enter deity ID (0 = none): ");
      }
      else
      {
        int rank;
        for (rank = 0; rank <= 8; ++rank)
          write_to_output(d, "%d) %s\r\n", rank, religion_rank_name(rank));
        write_to_output(d, "Enter temple rank (0 = none, 1..8): ");
      }
      return;
    }
    if (!strcasecmp(arg, "clan") || !strcasecmp(arg, "rank") || !strcasecmp(arg, "favor")) {
      OLC_MODE(d) = !strcasecmp(arg, "clan") ? MEDIT_CLAN :
                    !strcasecmp(arg, "rank") ? MEDIT_CLAN_RANK : MEDIT_CLAN_FAVOR;
      write_to_output(d, "Enter %s (0 clears; officer rank 1 is highest): ",
                      OLC_MODE(d) == MEDIT_CLAN ? "clan number (0..65534)" :
                      OLC_MODE(d) == MEDIT_CLAN_RANK ? "minimum clan rank (0..15)" : "minimum Favor rank (0..5)");
      return;
    }
    i = 0;
    switch (*arg)
    {
    case 'p':
    case 'P':
      medit_monster_preset_menu(d); return;
    case 't':
    case 'T':
      medit_monster_reference_menu(d, -1);
      return;
    case 'z':
    case 'Z':
    {
      /* List all available spec procs */
      int count = get_spec_func_count();
      int n;
      clear_screen(d);
      write_to_output(d, "Spec Procedures (0 = None)\r\n");
      for (n = 0; n < count; n++)
      {
        write_to_output(d, "%3d) %-25s%s", n + 1, get_spec_func_name_by_index(n),
                        ((n + 1) % 3 == 0 || n == count - 1) ? "\r\n" : "");
      }
      write_to_output(d, "\r\nEnter selection (0 to clear, Q to quit): ");
      OLC_MODE(d) = MEDIT_SPEC_PROC;
      return;
    }
    case 'q':
    case 'Q':
      if (OLC_VAL(d))
      { /* Anything been changed? */
        write_to_output(d, "Do you wish to save your changes? : ");
        OLC_MODE(d) = MEDIT_CONFIRM_SAVESTRING;
      }
      else
        cleanup_olc(d, CLEANUP_ALL);
      return;
    case '1':
      OLC_MODE(d) = MEDIT_SEX;
      medit_disp_sex(d);
      return;
    case '2':
      OLC_MODE(d) = MEDIT_KEYWORD;
      i--;
      break;
    case '3':
      OLC_MODE(d) = MEDIT_S_DESC;
      i--;
      break;
    case '4':
      OLC_MODE(d) = MEDIT_L_DESC;
      i--;
      break;
    case '5':
      OLC_MODE(d) = MEDIT_D_DESC;
      send_editor_help(d);
      write_to_output(d, "Enter mob description:\r\n\r\n");
      if (OLC_MOB(d)->player.description)
      {
        write_to_output(d, "%s", OLC_MOB(d)->player.description);
        oldtext = strdup(OLC_MOB(d)->player.description);
      }
      string_write(d, &OLC_MOB(d)->player.description, MAX_MOB_DESC, 0, oldtext);
      OLC_VAL(d) = 1;
      return;
    case '6':
      OLC_MODE(d) = MEDIT_POS;
      medit_disp_positions(d);
      return;
    case '7':
      OLC_MODE(d) = MEDIT_DEFAULT_POS;
      medit_disp_positions(d);
      return;
    case '8':
      OLC_MODE(d) = MEDIT_ATTACK;
      medit_disp_attack_types(d);
      return;
    case '9':
      OLC_MODE(d) = MEDIT_STATS_MENU;
      medit_disp_stats_menu(d);
      return;
    case 'g':
    case 'G':
      OLC_MODE(d) = MEDIT_RESISTANCES_MENU;
      medit_disp_resistances_menu(d);
      return;
    case 'r':
    case 'R':
      OLC_MODE(d) = MEDIT_RACE;
      medit_disp_race(d);
      return;
    case 'd':
    case 'D':
      OLC_MODE(d) = MEDIT_SUB_RACE_1;
      medit_disp_subrace1(d);
      return;
    case 'e':
    case 'E':
      OLC_MODE(d) = MEDIT_SUB_RACE_2;
      medit_disp_subrace2(d);
      return;
    case 'f':
    case 'F':
      OLC_MODE(d) = MEDIT_SUB_RACE_3;
      medit_disp_subrace3(d);
      return;
    case 'c':
    case 'C':
      OLC_MODE(d) = MEDIT_CLASS;
      medit_disp_class(d);
      return;
    case 'h':
    case 'H':
      medit_disp_add_feats(d);
      OLC_MODE(d) = MEDIT_ADD_FEATS;
      i--;
      return;
    case 'n':
    case 'N':
      medit_disp_add_spells(d);
      OLC_MODE(d) = MEDIT_ADD_SPELLS;
      i--;
      return;
    case 'i':
    case 'I':
      OLC_MODE(d) = MEDIT_SIZE;
      medit_disp_size(d);
      return;
    case 'j':
    case 'J': // walk-in
      write_to_output(d, "Please enter a new walkin with proper format:\r\n"
                         "Example:  $n stomps in from\r\n"
                         "Result:   The monster stomps in from the north.\r\n"
                         "<leave blank for default>\r\n: ");
      OLC_MODE(d) = MEDIT_WALKIN;
      i--;
      return;
    case 'k':
    case 'K': // walk-out
      write_to_output(d, "Please enter a new walkout with proper format:\r\n"
                         "Example:  $n stomps\r\n"
                         "Result:   The monster stomps north.\r\n"
                         "<leave blank for default>\r\n: ");
      OLC_MODE(d) = MEDIT_WALKOUT;
      i--;
      return;
    case 'l':
    case 'L':
      OLC_MODE(d) = MEDIT_ECHO_MENU;
      medit_disp_echo_menu(d);
      return;
    case 'a':
    case 'A':
      OLC_MODE(d) = MEDIT_NPC_FLAGS;
      medit_disp_mob_flags(d);
      return;
    case 'b':
    case 'B':
      OLC_MODE(d) = MEDIT_AFF_FLAGS;
      medit_disp_aff_flags(d);
      return;
    case 'u':
    case 'U':
      OLC_MODE(d) = MEDIT_AFF2_FLAGS;
      medit_disp_aff2_flags(d);
      return;
    case 'w':
    case 'W':
      write_to_output(d, "Copy what mob? ");
      OLC_MODE(d) = MEDIT_COPY;
      return;
    case 'x':
    case 'X':
      write_to_output(d, "Are you sure you want to delete this mobile? ");
      OLC_MODE(d) = MEDIT_DELETE;
      return;
    case 'm':
    case 'M':
      // We're setting this mob up with random descs/name and the right mob flags
      GET_REAL_RACE(OLC_MOB(d)) = RACE_TYPE_HUMANOID;
      GET_CLASS(OLC_MOB(d)) = CLASS_WARRIOR;
      GET_LEVEL(OLC_MOB(d)) = 10;
      medit_autoroll_stats(d);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_SENTIENT);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_SENTINEL);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_AWARE);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NOCHARM);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NOSUMMON);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NOSLEEP);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NOBASH);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NOBLIND);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NOKILL);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NODEAF);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NOFIGHT);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NOGRAPPLE);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NOSTEAL);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NO_AI);
      SET_BIT_AR(MOB_FLAGS(OLC_MOB(d)), MOB_NOCONFUSE);
      GET_REAL_SIZE(OLC_MOB(d)) = SIZE_MEDIUM;
      (OLC_MOB(d))->points.size = GET_REAL_SIZE(OLC_MOB(d));
      OLC_VAL(d) = TRUE;
      medit_disp_menu(d);
      write_to_output(
          d,
          "\r\nThe mob has been set with appropriate flags and settings for a plot mob.\r\n\r\n");
      return;
    case 'o':
    case 'O':
      GET_SEX(OLC_MOB(d)) = dice(1, 2);
      snprintf(t_buf, sizeof(t_buf), "%s %s",
               GET_SEX(OLC_MOB(d)) == SEX_MALE ? random_male_names[dice(1, NUM_MALE_NAMES) - 1]
                                               : random_female_names[dice(1, NUM_FEMALE_NAMES) - 1],
               random_surnames[dice(1, NUM_SURNAMES) - 1]);
      OLC_MOB(d)->player.name = strdup(t_buf);
      OLC_MOB(d)->player.short_descr = strdup(t_buf);
      snprintf(t_buf, sizeof(t_buf), "%s is here before you.", OLC_MOB(d)->player.short_descr);
      OLC_MOB(d)->player.long_descr = strdup(t_buf);
      snprintf(t_buf, sizeof(t_buf), "%s is a %s %s.\n", OLC_MOB(d)->player.short_descr,
               genders[GET_SEX(OLC_MOB(d))], race_list[dice(1, NUM_RACES) - 1].name);
      OLC_MOB(d)->player.description = strdup(t_buf);
      OLC_VAL(d) = TRUE;
      medit_disp_menu(d);
      write_to_output(d, "\r\nThe mob has been set with a random gender/name/description.\r\n\r\n");
      return;
    case 'v':
    case 'V':
      OLC_MODE(d) = MEDIT_PATH_DELAY;
      i++;
      write_to_output(d, "Enter Path Delay Count > ");
      return;
    case 's':
    case 'S':
      OLC_SCRIPT_EDIT_MODE(d) = SCRIPT_MAIN_MENU;
      dg_script_menu(d);
      return;
    default:
      medit_disp_menu(d);
      return;
    }
    if (i == 0)
      break;
    else if (i == 1)
      write_to_output(d, "\r\nEnter new value : ");
    else if (i == -1)
      write_to_output(d, "\r\nEnter new text :\r\n] ");
    else
      write_to_output(d, "Oops...\r\n");
    return;

  case MEDIT_ADD_ECHO:
    smash_tilde(arg);
    if (ECHO_COUNT(OLC_MOB(d)) >= 20)
    { // arbitrary maximum echos
      write_to_output(d, "This mobile has the maximum amount of echos allowed.\r\n");
      OLC_MODE(d) = MEDIT_ECHO_MENU;
      medit_disp_echo_menu(d);
      return;
    }
    if (arg && *arg)
    {
      char buf[MAX_INPUT_LENGTH] = {'\0'};
      if (!ECHO_ENTRIES(OLC_MOB(d)))
        CREATE(ECHO_ENTRIES(OLC_MOB(d)), char *, 1);
      else
        RECREATE(ECHO_ENTRIES(OLC_MOB(d)), char *, ECHO_COUNT(OLC_MOB(d)) + 1);
      snprintf(buf, sizeof(buf), "%s", delete_doubledollar(arg));
      ECHO_ENTRIES(OLC_MOB(d))
      [ECHO_COUNT(OLC_MOB(d))++] = strdup(buf);
      OLC_VAL(d) = TRUE;
    }

    OLC_MODE(d) = MEDIT_ECHO_MENU;
    medit_disp_echo_menu(d);
    return;

  case MEDIT_DELETE_ECHO:
    if ((j = atoi(arg)) <= 0 || j > ECHO_COUNT(OLC_MOB(d)))
    {
      OLC_MODE(d) = MEDIT_ECHO_MENU;
      medit_disp_echo_menu(d);
      return;
    }

    OLC_VAL(d) = TRUE;
    delete_echo_entry(OLC_MOB(d), j);
    OLC_MODE(d) = MEDIT_ECHO_MENU;
    medit_disp_echo_menu(d);
    return;

  case MEDIT_EDIT_ECHO:
    if ((j = atoi(arg)) <= 0 || j > ECHO_COUNT(OLC_MOB(d)))
    {
      OLC_MODE(d) = MEDIT_ECHO_MENU;
      medit_disp_echo_menu(d);
      return;
    }

    OLC_VAL(d) = j;
    OLC_MODE(d) = MEDIT_EDIT_ECHO_TEXT;
    write_to_output(d, "\r\nEnter new text :\r\n] ");
    return;

  case MEDIT_EDIT_ECHO_TEXT:
    smash_tilde(arg);

    if (arg && *arg)
    {
      char buf[MAX_INPUT_LENGTH] = {'\0'};
      snprintf(buf, sizeof(buf), "%s", delete_doubledollar(arg));
      if (ECHO_ENTRIES(OLC_MOB(d)) && ECHO_ENTRIES(OLC_MOB(d)) != NULL &&
          ECHO_ENTRIES(OLC_MOB(d))[OLC_VAL(d) - 1])
        free(ECHO_ENTRIES(OLC_MOB(d))[OLC_VAL(d) - 1]);
      ECHO_ENTRIES(OLC_MOB(d))
      [OLC_VAL(d) - 1] = strdup(buf);
    }
    else
      delete_echo_entry(OLC_MOB(d), OLC_VAL(d));

    OLC_VAL(d) = TRUE;
    medit_disp_echo_menu(d);
    return;

  case MEDIT_ECHO_FREQUENCY:
    ECHO_FREQ(OLC_MOB(d)) = LIMIT(i, 0, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_echo_menu(d);
    return;

  case MEDIT_ECHO_MENU:
    i = 0;
    switch (*arg)
    {
    case 'a':
    case 'A':
      OLC_MODE(d) = MEDIT_ADD_ECHO;
      i--;
      break;
    case 'd':
    case 'D':
      if (ECHO_COUNT(OLC_MOB(d)) <= 0)
      {
        write_to_output(d, "\r\nNo echos to delete.  Enter choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_DELETE_ECHO;
      write_to_output(d, "Delete which echo? [1-%d] : ", ECHO_COUNT(OLC_MOB(d)));
      return;
    case 'e':
    case 'E':
      if (ECHO_COUNT(OLC_MOB(d)) <= 0)
      {
        write_to_output(d, "\r\nNo echos to edit.  Enter choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_EDIT_ECHO;
      write_to_output(d, "Edit which echo? [1-%d] : ", ECHO_COUNT(OLC_MOB(d)));
      return;
    case 'f':
    case 'F':
      OLC_MODE(d) = MEDIT_ECHO_FREQUENCY;
      i++;
      break;
    case 'q':
    case 'Q':
      medit_disp_menu(d);
      return;
    case 't':
    case 'T':
      ECHO_SEQUENTIAL(OLC_MOB(d)) = !ECHO_SEQUENTIAL(OLC_MOB(d));
      OLC_VAL(d) = TRUE;
      medit_disp_echo_menu(d);
      return;
    case 'z':
    case 'Z':
      if (GET_LEVEL(d->character) >= LVL_STAFF)
      {
        ECHO_IS_ZONE(OLC_MOB(d)) = !ECHO_IS_ZONE(OLC_MOB(d));
        OLC_VAL(d) = TRUE;
        medit_disp_echo_menu(d);
      }
      else
      {
        write_to_output(
            d, "You need someone more privileged than you to enable zone echo.\r\nEnter choice : ");
      }
      return;
    default:
      medit_disp_echo_menu(d);
      return;
    }
    if (i == 0)
      break;
    else if (i == 1)
      write_to_output(d, "\r\nEnter new value : ");
    else if (i == -1)
      write_to_output(d, "\r\nEnter new text :\r\n] ");
    else
      write_to_output(d, "Oops...\r\n");
    return;

  case MEDIT_STATS_MENU:
    i = 0;
    switch (*arg)
    {
    case 'q':
    case 'Q':
      medit_disp_menu(d);
      return;
    case '1': /* Edit level */
      OLC_MODE(d) = MEDIT_LEVEL;
      i++;
      break;
    case '2': /* Autoroll stats */
      medit_autoroll_stats(d);
      medit_disp_stats_menu(d);
      OLC_VAL(d) = TRUE;
      return;
    case '3':
      OLC_MODE(d) = MEDIT_NUM_HP_DICE;
      i++;
      break;
    case '4':
      OLC_MODE(d) = MEDIT_SIZE_HP_DICE;
      i++;
      break;
    case '5':
      OLC_MODE(d) = MEDIT_ADD_HP;
      i++;
      break;
    case '6':
      OLC_MODE(d) = MEDIT_NDD;
      i++;
      break;
    case '7':
      OLC_MODE(d) = MEDIT_SDD;
      i++;
      break;
    case '8':
      OLC_MODE(d) = MEDIT_DAMROLL;
      i++;
      break;
    case 'a':
    case 'A':
      OLC_MODE(d) = MEDIT_AC;
      i++;
      break;
    case 'b':
    case 'B':
      OLC_MODE(d) = MEDIT_EXP;
      i++;
      break;
    case 'c':
    case 'C':
      OLC_MODE(d) = MEDIT_GOLD;
      i++;
      break;
    case 'd':
    case 'D':
      OLC_MODE(d) = MEDIT_HITROLL;
      i++;
      break;
    case 'e':
    case 'E':
      OLC_MODE(d) = MEDIT_ALIGNMENT;
      disp_align_menu(d);
      i++;
      break;
    case 'r':
    case 'R':
      OLC_MODE(d) = MEDIT_DR;
      i++;
      break;
    case 'f':
    case 'F':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_STR;
      i++;
      break;
    case 'g':
    case 'G':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_INT;
      i++;
      break;
    case 'h':
    case 'H':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_WIS;
      i++;
      break;
    case 'i':
    case 'I':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_DEX;
      i++;
      break;
    case 'j':
    case 'J':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_CON;
      i++;
      break;
    case 'k':
    case 'K':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_CHA;
      i++;
      break;
    case 'l':
    case 'L':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_PARA;
      i++;
      break;
    case 'm':
    case 'M':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_ROD;
      i++;
      break;
    case 'n':
    case 'N':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_PETRI;
      i++;
      break;
    case 'o':
    case 'O':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_BREATH;
      i++;
      break;
    case 'p':
    case 'P':
      if (!CONFIG_MEDIT_ADVANCED)
      {
        write_to_output(d, "Invalid Choice!\r\nEnter Choice : ");
        return;
      }
      OLC_MODE(d) = MEDIT_SPELL;
      i++;
      break;
    default:
      medit_disp_stats_menu(d);
      return;
    }
    if (i == 0)
      break;
    else if (i == 1)
      write_to_output(d, "\r\nEnter new value : ");
    else if (i == -1)
      write_to_output(d, "\r\nEnter new text :\r\n] ");
    else
      write_to_output(d, "Oops...\r\n");
    return;

  case MEDIT_RESISTANCES_MENU:
    i = 0;
    switch (*arg)
    {
    case 'q':
    case 'Q':
      medit_disp_menu(d);
      return;
    case 'a':
    case 'A':
      OLC_MODE(d) = MEDIT_DAM_FIRE;
      i++;
      break;
    case 'b':
    case 'B':
      OLC_MODE(d) = MEDIT_DAM_COLD;
      i++;
      break;
    case 'c':
    case 'C':
      OLC_MODE(d) = MEDIT_DAM_AIR;
      i++;
      break;
    case 'd':
    case 'D':
      OLC_MODE(d) = MEDIT_DAM_EARTH;
      i++;
      break;
    case 'e':
    case 'E':
      OLC_MODE(d) = MEDIT_DAM_ACID;
      i++;
      break;
    case 'f':
    case 'F':
      OLC_MODE(d) = MEDIT_DAM_HOLY;
      i++;
      break;
    case 'g':
    case 'G':
      OLC_MODE(d) = MEDIT_DAM_ELECTRIC;
      i++;
      break;
    case 'h':
    case 'H':
      OLC_MODE(d) = MEDIT_DAM_UNHOLY;
      i++;
      break;
    case 'i':
    case 'I':
      OLC_MODE(d) = MEDIT_DAM_SLICE;
      i++;
      break;
    case 'j':
    case 'J':
      OLC_MODE(d) = MEDIT_DAM_PUNCTURE;
      i++;
      break;
    case 'k':
    case 'K':
      OLC_MODE(d) = MEDIT_DAM_BLUDGEON;
      i++;
      break;
    case 'l':
    case 'L':
      OLC_MODE(d) = MEDIT_DAM_SOUND;
      i++;
      break;
    case 'm':
    case 'M':
      OLC_MODE(d) = MEDIT_DAM_POISON;
      i++;
      break;
    case 'n':
    case 'N':
      OLC_MODE(d) = MEDIT_DAM_DISEASE;
      i++;
      break;
    case 'o':
    case 'O':
      OLC_MODE(d) = MEDIT_DAM_NEGATIVE;
      i++;
      break;
    case 'p':
    case 'P':
      OLC_MODE(d) = MEDIT_DAM_ILLUSION;
      i++;
      break;
    case 'r':
    case 'R':
      OLC_MODE(d) = MEDIT_DAM_MENTAL;
      i++;
      break;
    case 's':
    case 'S':
      OLC_MODE(d) = MEDIT_DAM_LIGHT;
      i++;
      break;
    case 't':
    case 'T':
      OLC_MODE(d) = MEDIT_DAM_ENERGY;
      i++;
      break;
    case 'u':
    case 'U':
      OLC_MODE(d) = MEDIT_DAM_WATER;
      i++;
      break;
    case 'v':
    case 'V':
      OLC_MODE(d) = MEDIT_DAM_FORCE;
      i++;
      break;
    default:
      medit_disp_resistances_menu(d);
      return;
    }
    if (i == 0)
      break;
    else if (i == 1)
      write_to_output(d, "\r\nEnter new value : ");
    else
      write_to_output(d, "Oops...\r\n");
    return;

  case OLC_SCRIPT_EDIT:
    if (dg_script_edit_parse(d, arg))
      return;
    break;

  case MEDIT_KEYWORD:
    smash_tilde(arg);
    if (GET_ALIAS(OLC_MOB(d)))
      free(GET_ALIAS(OLC_MOB(d)));
    GET_ALIAS(OLC_MOB(d)) = str_udup(arg);
    break;

  case MEDIT_S_DESC:
    smash_tilde(arg);
    if (GET_SDESC(OLC_MOB(d)))
      free(GET_SDESC(OLC_MOB(d)));
    GET_SDESC(OLC_MOB(d)) = str_udup(arg);
    break;

  case MEDIT_L_DESC:
    smash_tilde(arg);
    if (GET_LDESC(OLC_MOB(d)))
      free(GET_LDESC(OLC_MOB(d)));
    if (arg && *arg)
    {
      char buf[MAX_INPUT_LENGTH] = {'\0'};
      snprintf(buf, sizeof(buf), "%s\r\n", arg);
      GET_LDESC(OLC_MOB(d)) = strdup(buf);
    }
    else
      GET_LDESC(OLC_MOB(d)) = strdup("undefined");

    break;

  case MEDIT_D_DESC:
    /*
     * We should never get here.
     */
    cleanup_olc(d, CLEANUP_ALL);
    mudlog(BRF, LVL_BUILDER, TRUE, "SYSERR: OLC: medit_parse(): Reached D_DESC case!");
    write_to_output(d, "Oops...\r\n");
    break;

  case MEDIT_WALKIN:
    smash_tilde(arg);
    if (GET_WALKIN(OLC_MOB(d)))
      free(GET_WALKIN(OLC_MOB(d)));
    if (arg && *arg)
    {
      char buf[MAX_INPUT_LENGTH] = {'\0'};
      snprintf(buf, sizeof(buf), "%s", delete_doubledollar(arg));
      GET_WALKIN(OLC_MOB(d)) = strdup(buf);
    }
    else
      GET_WALKIN(OLC_MOB(d)) = NULL;
    break;

  case MEDIT_WALKOUT:
    smash_tilde(arg);
    if (GET_WALKOUT(OLC_MOB(d)))
      free(GET_WALKOUT(OLC_MOB(d)));
    if (arg && *arg)
    {
      char buf[MAX_INPUT_LENGTH] = {'\0'};
      snprintf(buf, sizeof(buf), "%s", delete_doubledollar(arg));
      GET_WALKOUT(OLC_MOB(d)) = strdup(buf);
    }
    else
      GET_WALKOUT(OLC_MOB(d)) = NULL;
    break;

  case MEDIT_NPC_FLAGS:
    if ((i = atoi(arg)) <= 0)
      break;
    else if ((j = medit_get_mob_flag_by_number(i)) == -1)
    {
      write_to_output(d, "Invalid choice!\r\n");
      write_to_output(d, "Enter mob flags (0 to quit) :");
      return;
    }
    else if (j <= NUM_MOB_FLAGS)
    {
      TOGGLE_BIT_AR(MOB_FLAGS(OLC_MOB(d)), (j));
      if ((j == MOB_BLOCK_RELIGION || j == MOB_BLOCK_TEMPLE_RANK) &&
          MOB_FLAGGED(OLC_MOB(d), j) && !religion_mob_valid(OLC_MOB(d)))
      {
        TOGGLE_BIT_AR(MOB_FLAGS(OLC_MOB(d)), (j));
        write_to_output(d, "Set a valid deity first; Block-Temple-Rank also needs rank 1..8.\r\n");
      }
    }
    medit_disp_mob_flags(d);
    return;

  case MEDIT_AFF_FLAGS:
    if ((i = atoi(arg)) <= 0)
      break;
    else if (i <= NUM_AFF_FLAGS)
      TOGGLE_BIT_AR(AFF_FLAGS(OLC_MOB(d)), i);

    /* Remove unwanted bits right away. */
    REMOVE_BIT_AR(AFF_FLAGS(OLC_MOB(d)), AFF_CHARM);
    REMOVE_BIT_AR(AFF_FLAGS(OLC_MOB(d)), AFF_POISON);
    REMOVE_BIT_AR(AFF_FLAGS(OLC_MOB(d)), AFF_ACID_COAT);
    REMOVE_BIT_AR(AFF_FLAGS(OLC_MOB(d)), AFF_SLEEP);
    medit_disp_aff_flags(d);
    return;

  case MEDIT_AFF2_FLAGS:
    if ((i = atoi(arg)) <= 0)
      break;
    else if (i <= NUM_AFF2_FLAGS)
      TOGGLE_BIT_AR(AFF2_FLAGS(OLC_MOB(d)), i);
    medit_disp_aff2_flags(d);
    return;

    /* Numerical responses. */

  case MEDIT_SEX:
    GET_SEX(OLC_MOB(d)) = LIMIT(i - 1, 0, NUM_GENDERS - 1);
    break;

  case MEDIT_HITROLL:
    GET_HITROLL(OLC_MOB(d)) = LIMIT(i, 0, 50);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_DAMROLL:
    GET_DAMROLL(OLC_MOB(d)) = LIMIT(i, 0, 50);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_NDD:
    GET_NDD(OLC_MOB(d)) = LIMIT(i, 0, 30);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_SDD:
    GET_SDD(OLC_MOB(d)) = LIMIT(i, 0, 127);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_NUM_HP_DICE:
    GET_HIT(OLC_MOB(d)) = LIMIT(i, 0, 30);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_SIZE_HP_DICE:
    GET_PSP(OLC_MOB(d)) = LIMIT(i, 0, 1000);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_ADD_HP:
    GET_MOVE(OLC_MOB(d)) = LIMIT(i, 0, 30000);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_AC:
    (OLC_MOB(d))->points.armor = LIMIT(i, 0, 600);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_EXP:
    GET_EXP(OLC_MOB(d)) = LIMIT(i, 0, MAX_MOB_EXP);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_GOLD:
    GET_GOLD(OLC_MOB(d)) = LIMIT(i, 0, MAX_MOB_GOLD);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_STR:
    (OLC_MOB(d))->aff_abils.str = LIMIT(i, 3, 50);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_INT:
    GET_INT(OLC_MOB(d)) = LIMIT(i, 3, 50);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_WIS:
    GET_WIS(OLC_MOB(d)) = LIMIT(i, 3, 50);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_DEX:
    (OLC_MOB(d))->aff_abils.dex = LIMIT(i, 3, 50);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_CON:
    (OLC_MOB(d))->aff_abils.con = LIMIT(i, 3, 50);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_CHA:
    GET_CHA(OLC_MOB(d)) = LIMIT(i, 3, 50);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_DR:
    GET_DR_MOD(OLC_MOB(d)) = LIMIT(i, 0, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_PARA:
    GET_SAVE(OLC_MOB(d), SAVING_FORT) = LIMIT(i, 0, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_ROD:
    GET_SAVE(OLC_MOB(d), SAVING_REFL) = LIMIT(i, 0, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_PETRI:
    GET_SAVE(OLC_MOB(d), SAVING_WILL) = LIMIT(i, 0, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_BREATH:
    GET_SAVE(OLC_MOB(d), SAVING_POISON) = LIMIT(i, 0, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_SPELL:
    GET_SAVE(OLC_MOB(d), SAVING_DEATH) = LIMIT(i, 0, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_DAM_FIRE:
    GET_RESISTANCES(OLC_MOB(d), DAM_FIRE) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_COLD:
    GET_RESISTANCES(OLC_MOB(d), DAM_COLD) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_AIR:
    GET_RESISTANCES(OLC_MOB(d), DAM_AIR) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_EARTH:
    GET_RESISTANCES(OLC_MOB(d), DAM_EARTH) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_ACID:
    GET_RESISTANCES(OLC_MOB(d), DAM_ACID) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_HOLY:
    GET_RESISTANCES(OLC_MOB(d), DAM_HOLY) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_ELECTRIC:
    GET_RESISTANCES(OLC_MOB(d), DAM_ELECTRIC) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_UNHOLY:
    GET_RESISTANCES(OLC_MOB(d), DAM_UNHOLY) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_SLICE:
    GET_RESISTANCES(OLC_MOB(d), DAM_SLICE) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_PUNCTURE:
    GET_RESISTANCES(OLC_MOB(d), DAM_PUNCTURE) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_FORCE:
    GET_RESISTANCES(OLC_MOB(d), DAM_FORCE) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_BLUDGEON:
    GET_RESISTANCES(OLC_MOB(d), DAM_BLUDGEON) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_SOUND:
    GET_RESISTANCES(OLC_MOB(d), DAM_SOUND) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_POISON:
    GET_RESISTANCES(OLC_MOB(d), DAM_POISON) = LIMIT(i, -100, 100);
    GET_RESISTANCES(OLC_MOB(d), DAM_CELESTIAL_POISON) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_DISEASE:
    GET_RESISTANCES(OLC_MOB(d), DAM_DISEASE) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_NEGATIVE:
    GET_RESISTANCES(OLC_MOB(d), DAM_NEGATIVE) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_ILLUSION:
    GET_RESISTANCES(OLC_MOB(d), DAM_ILLUSION) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_MENTAL:
    GET_RESISTANCES(OLC_MOB(d), DAM_MENTAL) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_LIGHT:
    GET_RESISTANCES(OLC_MOB(d), DAM_LIGHT) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_ENERGY:
    GET_RESISTANCES(OLC_MOB(d), DAM_ENERGY) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;
  case MEDIT_DAM_WATER:
    GET_RESISTANCES(OLC_MOB(d), DAM_WATER) = LIMIT(i, -100, 100);
    OLC_VAL(d) = TRUE;
    medit_disp_resistances_menu(d);
    return;

  case MEDIT_POS:
    /* the menu starts with value 1, which is 1 greater than defines */
    i--;
    if (i == POS_FIGHTING)
      i = POS_STANDING;
    GET_POS(OLC_MOB(d)) = LIMIT(i, 0, NUM_POSITIONS);
    break;

  case MEDIT_DEFAULT_POS:
    /* the menu starts with value 1, which is 1 greater than defines */
    i--;
    if (i == POS_FIGHTING)
      i = POS_STANDING;
    GET_DEFAULT_POS(OLC_MOB(d)) = LIMIT(i, 0, NUM_POSITIONS);
    break;

  case MEDIT_ATTACK:
    GET_ATTACK(OLC_MOB(d)) = LIMIT(i, 0, NUM_ATTACK_TYPES - 1);
    break;

  case MEDIT_LEVEL:
    GET_LEVEL(OLC_MOB(d)) = LIMIT(i, 1, LVL_IMPL);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

    /*
            "0) Lawful Good\r\n"
            "1) Neutral Good\r\n"
            "2) Chaotic Good\r\n"
            "3) Lawful Neutral\r\n"
            "4) True Neutral\r\n"
            "5) Chaotic Neutral\r\n"
            "6) Lawful Evil\r\n"
            "7) Neutral Evil\r\n"
            "8) Chaotic Evil\r\n\r\n"*/
  case MEDIT_ALIGNMENT:
    if (i < 0 || i > (NUM_ALIGNMENTS - 1))
    {
      write_to_output(d, "\r\nInvalid choice!\r\n");
      return;
    }
    set_alignment(OLC_MOB(d), i);
    OLC_VAL(d) = TRUE;
    medit_disp_stats_menu(d);
    return;

  case MEDIT_RACE:
    if (i == 99)
      GET_REAL_RACE(OLC_MOB(d)) = rand_number(1, NUM_RACE_TYPES - 1);
    else
      GET_REAL_RACE(OLC_MOB(d)) = LIMIT(i, 0, NUM_RACE_TYPES - 1);
    break;

  case MEDIT_SUB_RACE_1:
    if (i == 99)
      GET_SUBRACE(OLC_MOB(d), 0) = rand_number(1, NUM_SUB_RACES - 1);
    else
      GET_SUBRACE(OLC_MOB(d), 0) = LIMIT(i, 0, NUM_SUB_RACES - 1);
    break;

  case MEDIT_SUB_RACE_2:
    if (i == 99)
      GET_SUBRACE(OLC_MOB(d), 1) = rand_number(1, NUM_SUB_RACES - 1);
    else
      GET_SUBRACE(OLC_MOB(d), 1) = LIMIT(i, 0, NUM_SUB_RACES - 1);
    break;

  case MEDIT_SUB_RACE_3:
    if (i == 99)
      GET_SUBRACE(OLC_MOB(d), 2) = rand_number(1, NUM_SUB_RACES - 1);
    else
      GET_SUBRACE(OLC_MOB(d), 2) = LIMIT(i, 0, NUM_SUB_RACES - 1);
    break;

  case MEDIT_CLASS:
    if (i == 99)
      GET_CLASS(OLC_MOB(d)) = rand_number(0, NUM_CLASSES - 1);
    else
      GET_CLASS(OLC_MOB(d)) = LIMIT(i, 0, NUM_CLASSES - 1);
    break;


  case MEDIT_ADD_FEATS:

    if (arg && *arg)
    {
      if (is_abbrev(arg, "quit") || is_abbrev(arg, "QUIT"))
      {
        break;
      }

      if (is_abbrev(arg, "addclassfeats"))
      {
        medit_add_class_feats(d);
        medit_disp_add_feats(d);
        return;
      }

      if (is_abbrev(arg, "erase"))
      {
        medit_clear_all_feats(d);
        medit_disp_add_feats(d);
        return;
      }

      for (k = 0; k < FEAT_LAST_FEAT; k++)
      {
        if (is_abbrev(arg, feat_list[k].name))
        {
          if (feat_list[k].can_stack && feat_list[k].in_game)
          {
            write_to_output(d, "How many ranks do you want to add? (0 to remove feat): ");
            OLC_MOB(d)->mob_specials.temp_feat = k;
            OLC_MODE(d) = MEDIT_SET_FEAT_RANKS;
            return;
          }
          else
          {
            if (MOB_HAS_FEAT(OLC_MOB(d), k))
              MOB_SET_FEAT(OLC_MOB(d), k, 0);
            else
              MOB_SET_FEAT(OLC_MOB(d), k, 1);
          }
          medit_disp_add_feats(d);
          return;
        }
      }
    }
    else
    {
      write_to_output(d, "Please enter the name of the feat you would like to toggle.\r\n");
      medit_disp_add_feats(d);
      return;
    }
    write_to_output(d, "That is not a valid feat.");
    medit_disp_add_feats(d);
    return;

  case MEDIT_ADD_SPELLS:

    if (arg && *arg)
    {
      if (is_abbrev(arg, "quit") || is_abbrev(arg, "QUIT"))
      {
        break;
      }

      if (is_abbrev(arg, "erase"))
      {
        medit_clear_all_spells(d);
        medit_disp_add_spells(d);
        return;
      }

      for (k = 1; k < NUM_SPELLS; k++)
      {
        if (is_abbrev(arg, spell_info[k].name))
        {
          if (MOB_KNOWS_SPELL(OLC_MOB(d), k))
            MOB_KNOWS_SPELL(OLC_MOB(d), k) = 0;
          else
            MOB_KNOWS_SPELL(OLC_MOB(d), k) = 1;
          medit_disp_add_spells(d);
          return;
        }
      }
    }
    else
    {
      write_to_output(d, "Please enter the name of the spell you would like to toggle.\r\n");
      medit_disp_add_spells(d);
      return;
    }
    write_to_output(d, "That is not a valid spell.");
    medit_disp_add_spells(d);
    return;

  case MEDIT_SET_FEAT_RANKS:
    if (OLC_MOB(d)->mob_specials.temp_feat < 0 ||
        OLC_MOB(d)->mob_specials.temp_feat >= FEAT_LAST_FEAT)
    {
      write_to_output(d, "The feat selected is invalid.\r\n");
      break;
    }
    MOB_SET_FEAT(OLC_MOB(d), OLC_MOB(d)->mob_specials.temp_feat, i);
    medit_disp_add_feats(d);
    OLC_MODE(d) = MEDIT_ADD_FEATS;
    return;

  case MEDIT_SIZE:
    GET_REAL_SIZE(OLC_MOB(d)) = LIMIT(i, 0, NUM_SIZES - 1);
    (OLC_MOB(d))->points.size = GET_REAL_SIZE(OLC_MOB(d));
    break;

  case MEDIT_PATH_DELAY:
    PATH_SIZE(OLC_MOB(d)) = 0;
    PATH_RESET(OLC_MOB(d)) = atoi(arg);
    PATH_DELAY(OLC_MOB(d)) = PATH_RESET(OLC_MOB(d));
    write_to_output(d, "Begin path...\r\n");
    write_to_output(d, "Enter value for path (room vnum to move mobile)\r\n");
    OLC_MODE(d) = MEDIT_PATH_EDIT;
    return; /* this will jump immediately to path edit below */
    break;

  case MEDIT_PATH_EDIT:
    write_to_output(d, "Enter next value for path (terminate with 0)\r\n");
    if (atoi(arg) && PATH_SIZE(OLC_MOB(d)) < MAX_PATH - 1)
    {
      GET_PATH(OLC_MOB(d), PATH_SIZE(OLC_MOB(d))++) = atoi(arg);
      write_to_output(d, "Value received!  Continuing...\r\n");
      return;
    }
    break;

  case MEDIT_COPY:
    if ((i = real_mobile(atoi(arg))) != NOWHERE)
    {
      medit_setup_existing(d, i, QMODE_QCOPY);
    }
    else
      write_to_output(d, "That mob does not exist.\r\n");
    break;

  case MEDIT_DELETE:
    if (*arg == 'y' || *arg == 'Y')
    {
      if (delete_mobile(GET_MOB_RNUM(OLC_MOB(d))) != NOBODY)
        write_to_output(d, "Mobile deleted.\r\n");
      else
        write_to_output(d, "Couldn't delete the mobile!\r\n");

      cleanup_olc(d, CLEANUP_ALL);
      return;
    }
    else if (*arg == 'n' || *arg == 'N')
    {
      medit_disp_menu(d);
      OLC_MODE(d) = MEDIT_MAIN_MENU;
      return;
    }
    else
      write_to_output(d, "Please answer 'Y' or 'N': ");
    break;

  default:
    /* We should never get here. */
    cleanup_olc(d, CLEANUP_ALL);
    mudlog(BRF, LVL_BUILDER, TRUE, "SYSERR: OLC: medit_parse(): Reached default case!");
    write_to_output(d, "Oops...\r\n");
    break;
  }

  /* END OF CASE If we get here, we have probably changed something, and now want
     to return to main menu.  Use OLC_VAL as a 'has changed' flag */

  OLC_VAL(d) = TRUE;
  medit_disp_menu(d);
}

void medit_string_cleanup(struct descriptor_data *d, int terminator)
{
  switch (OLC_MODE(d))
  {
  case MEDIT_D_DESC:
  default:
    medit_disp_menu(d);
    break;
  }
}

/* function to set a ch (mob) to correct stats */
/* an important note about mobiles besides these values:
   1)  their attack rotation will match their class/level
   2)  their BAB will match their class/level
   3)  their saving-throws will match their class/level
 */
void autoroll_mob(struct char_data *mob, bool realmode, bool summoned)
{
  int level = 0, bonus = 0;
  int armor_class = 100; /* base 10 AC */

  /* this variable is to avoid confusion:  GET_MOVE() is actually hps for
   !realmode in this context */
  int mobs_hps = GET_MOVE(mob);

  if (realmode)
    mobs_hps = GET_MAX_HIT(mob);

  /* first cap level at LVL_IMPL */
  level = GET_LEVEL(mob);
  level = GET_LEVEL(mob) = LIMIT(level, 1, LVL_IMPL);

  /* hit points roll */
  GET_HIT(mob) = 1;              /* number of hitpoint dice */
  GET_PSP(mob) = dice(1, level); /* size of hitpoint dice   */

  /* damroll */
  GET_DAMROLL(mob) = (level / 6) + 1; /* damroll (dam bonus) 1-6 */

  /* hitroll (remember that mobiles are using their class BAB already) */
  GET_HITROLL(mob) = (level / 6) + 1;

  /* saving throws (bonus) */
  GET_SAVE(mob, SAVING_FORT) = level / 4;
  GET_SAVE(mob, SAVING_REFL) = level / 4;
  GET_SAVE(mob, SAVING_WILL) = level / 4;
  GET_SAVE(mob, SAVING_POISON) = level / 4;
  GET_SAVE(mob, SAVING_DEATH) = level / 4;

  /* stats, default */
  (mob)->aff_abils.str = 10;
  (mob)->aff_abils.dex = 10;
  (mob)->aff_abils.con = 10;
  GET_INT(mob) = 10;
  GET_WIS(mob) = 10;
  GET_CHA(mob) = 10;
  bonus = level / 2; // bonus applied to stats

  /* hp, default */
  mobs_hps = (level * level) + (level * 10);

  /* damage dice default */
  GET_NDD(mob) = 1;     /* number damage dice */
  GET_SDD(mob) = level; /* size of damage dice */

  /* armor class default, d20 system * 10 */
  armor_class += level * 10; // 110 (11) - 400 (40)

  /* exp and gold */
  GET_EXP(mob) = (level * level * 75);
  GET_GOLD(mob) = (level * 10);

  /* class modifications to base */
  switch (GET_CLASS(mob))
  {
  case CLASS_WIZARD:
    mobs_hps = mobs_hps * 2 / 5;
    GET_SDD(mob) = GET_SDD(mob) * 2 / 5;
    armor_class -= 60;
    GET_INT(mob) += bonus;
    (mob)->aff_abils.dex += bonus;
    break;
  case CLASS_PSIONICIST:
    mobs_hps = mobs_hps * 2 / 5;
    GET_SDD(mob) = GET_SDD(mob) * 2 / 5;
    armor_class -= 60;
    GET_INT(mob) += bonus;
    (mob)->aff_abils.dex += bonus;
    GET_PSP(mob) = GET_LEVEL(mob) * 5;
    break;
  case CLASS_SORCERER:
    GET_CHA(mob) += bonus;
    (mob)->aff_abils.dex += bonus;
    mobs_hps = mobs_hps * 2 / 5;
    GET_SDD(mob) = GET_SDD(mob) * 2 / 5;
    armor_class -= 60;
    break;
  case CLASS_NECROMANCER:
    GET_CHA(mob) += bonus;
    (mob)->aff_abils.dex += bonus;
    mobs_hps = mobs_hps * 2 / 5;
    GET_SDD(mob) = GET_SDD(mob) * 2 / 5;
    armor_class -= 60;
    break;
  case CLASS_ROGUE:
    //    case CLASS_ASSASSIN:
    //    case CLASS_SHADOW_DANCER:
    (mob)->aff_abils.dex += bonus;
    (mob)->aff_abils.str += bonus;
    mobs_hps = mobs_hps * 3 / 5;
    armor_class -= 50;
    break;
  case CLASS_BARD:
    GET_CHA(mob) += bonus;
    (mob)->aff_abils.dex += bonus;
    GET_SDD(mob) = GET_SDD(mob) * 4 / 5;
    mobs_hps = mobs_hps * 3 / 5;
    armor_class -= 50;
    break;
  case CLASS_MONK:
    GET_WIS(mob) += bonus;
    (mob)->aff_abils.dex += bonus;
    mobs_hps = mobs_hps * 4 / 5;
    armor_class -= 60; // they will still get wis bonus
    break;
  case CLASS_CLERIC:
    (mob)->aff_abils.str += bonus;
    GET_WIS(mob) += bonus;
    GET_SDD(mob) = GET_SDD(mob) * 4 / 5;
    mobs_hps = mobs_hps * 4 / 5;
    armor_class -= 10;
    break;
  case CLASS_DRUID:
  case CLASS_SHIFTER:
    GET_WIS(mob) += bonus;
    (mob)->aff_abils.dex += bonus;
    GET_SDD(mob) = GET_SDD(mob) * 4 / 5;
    mobs_hps = mobs_hps * 4 / 5;
    armor_class -= 50;
    break;
  case CLASS_BERSERKER:
  case CLASS_STALWART_DEFENDER:
    (mob)->aff_abils.str += bonus;
    (mob)->aff_abils.con += bonus;
    mobs_hps = mobs_hps * 6 / 5;
    armor_class -= 40;
    break;
  case CLASS_RANGER:
  case CLASS_DUELIST:
    (mob)->aff_abils.str += bonus;
    (mob)->aff_abils.dex += bonus;
    armor_class -= 50;
    break;
  case CLASS_SACRED_FIST:
    (mob)->aff_abils.wis += bonus;
    (mob)->aff_abils.dex += bonus;
    armor_class -= 50;
    break;
  case CLASS_WARRIOR:
    (mob)->aff_abils.str += bonus;
    (mob)->aff_abils.con += bonus;
    break;
  case CLASS_WEAPON_MASTER:
    (mob)->aff_abils.str += bonus;
    (mob)->aff_abils.dex += bonus;
    break;
  case CLASS_ARCANE_ARCHER:
    GET_INT(mob) += bonus;
    (mob)->aff_abils.dex += bonus;
    (mob)->aff_abils.cha += bonus;
    break;
  case CLASS_ARCANE_SHADOW:
    GET_INT(mob) += bonus;
    (mob)->aff_abils.dex += bonus;
    GET_INT(mob) += bonus;
    break;
  case CLASS_ELDRITCH_KNIGHT:
    GET_INT(mob) += bonus;
    (mob)->aff_abils.str += bonus;
    GET_INT(mob) += bonus;
    break;
  case CLASS_DRAGON_DISCIPLE:
    (mob)->aff_abils.str += bonus;
    (mob)->aff_abils.con += bonus;
    GET_INT(mob) += bonus;
    break;
  case CLASS_PALADIN:
    (mob)->aff_abils.str += bonus;
    GET_CHA(mob) += bonus;
    break;
  case CLASS_MYSTIC_THEURGE:
    mobs_hps = mobs_hps * 3 / 5;         // Average of cleric (4) and wizard (2)
    GET_SDD(mob) = GET_SDD(mob) * 3 / 5; // Average of cleric (4) and wizard (2)
    armor_class -= 60;                   // Use wizard-level AC.
    // Wizard stat bonuses
    GET_INT(mob) += bonus;
    (mob)->aff_abils.dex += bonus;
    // Cleric stat bonuses
    (mob)->aff_abils.str += bonus;
    GET_WIS(mob) += bonus;
    break;

  default:
    /* if we ned up here, just using wizard stats as default */
    mobs_hps = mobs_hps * 2 / 5;
    GET_SDD(mob) = GET_SDD(mob) * 2 / 5;
    armor_class -= 60;
    break;
  }

  /* racial mods */
  switch (GET_RACE(mob))
  {
  case RACE_TYPE_HUMANOID:
    break;
  case RACE_TYPE_UNDEAD:
    break;
  case RACE_TYPE_ANIMAL:
    GET_INT(mob) -= 7;
    GET_WIS(mob) -= 7;
    GET_CHA(mob) -= 7;
    GET_SAVE(mob, SAVING_FORT) += 4;
    GET_SAVE(mob, SAVING_REFL) += 4;
    GET_GOLD(mob) = 0;
    break;
  case RACE_TYPE_DRAGON:
    (mob)->aff_abils.dex += 6;
    (mob)->aff_abils.str += 6;
    (mob)->aff_abils.con += 6;
    GET_CHA(mob) += 6;
    GET_INT(mob) += 6;
    GET_WIS(mob) += 6;
    GET_SAVE(mob, SAVING_FORT) += 4;
    GET_SAVE(mob, SAVING_REFL) += 4;
    GET_SAVE(mob, SAVING_WILL) += 4;
    GET_SPELL_RES(mob) = 10 + level;
    break;
  case RACE_TYPE_GIANT:
    (mob)->aff_abils.str += 4;
    (mob)->aff_abils.con += 4;
    (mob)->aff_abils.dex -= 7;
    if (GET_SIZE(mob) < SIZE_LARGE)
      GET_REAL_SIZE(mob) = SIZE_LARGE;
    break;
  case RACE_TYPE_ABERRATION:
    GET_SAVE(mob, SAVING_WILL) += 4;
    break;
  case RACE_TYPE_CONSTRUCT:
    (mob)->aff_abils.str += 4;
    (mob)->aff_abils.con += 4;
    GET_SAVE(mob, SAVING_WILL) -= 4;
    GET_SAVE(mob, SAVING_FORT) -= 4;
    GET_SAVE(mob, SAVING_REFL) -= 4;
    break;
  case RACE_TYPE_ELEMENTAL:
    break;
  case RACE_TYPE_FEY:
    GET_SAVE(mob, SAVING_REFL) += 4;
    GET_SAVE(mob, SAVING_WILL) += 4;
    break;
  case RACE_TYPE_MAGICAL_BEAST:
    GET_SAVE(mob, SAVING_FORT) += 4;
    GET_SAVE(mob, SAVING_REFL) += 4;
    break;
  case RACE_TYPE_MONSTROUS_HUMANOID:
    break;
  case RACE_TYPE_OOZE:
    GET_SAVE(mob, SAVING_WILL) -= 4;
    GET_SAVE(mob, SAVING_FORT) -= 4;
    GET_SAVE(mob, SAVING_REFL) -= 4;
    break;
  case RACE_TYPE_OUTSIDER:
    break;
  case RACE_TYPE_PLANT:
    GET_GOLD(mob) = 0;
    break;
  case RACE_TYPE_VERMIN:
    GET_GOLD(mob) = 0;
    break;
  default:
    break;
  }

  /* group-required mobiles will be levels 31-34 */
  if (GET_LEVEL(mob) > 30)
  {
    int bonus_level = GET_LEVEL(mob) - 30;

    mobs_hps *= (bonus_level * 2);
    GET_DAMROLL(mob) += bonus_level;
    GET_EXP(mob) += (bonus_level * 5000);
    GET_GOLD(mob) += (bonus_level * 50);
  }

  (mob)->points.armor = armor_class;

  /* make sure mobs do at least 1d4 damage */
  if (GET_SDD(mob) < 4)
    GET_SDD(mob) = 4;

  /* we're auto-statting a live mob */
  if (realmode)
  {
    GET_REAL_DAMROLL(mob) = GET_DAMROLL(mob);
    GET_REAL_HITROLL(mob) = GET_HITROLL(mob);
    GET_REAL_SAVE(mob, SAVING_FORT) = GET_SAVE(mob, SAVING_FORT);
    GET_REAL_SAVE(mob, SAVING_REFL) = GET_SAVE(mob, SAVING_REFL);
    GET_REAL_SAVE(mob, SAVING_WILL) = GET_SAVE(mob, SAVING_WILL);
    GET_REAL_SAVE(mob, SAVING_POISON) = GET_SAVE(mob, SAVING_POISON);
    GET_REAL_SAVE(mob, SAVING_DEATH) = GET_SAVE(mob, SAVING_DEATH);
    GET_REAL_AC(mob) = GET_AC(mob);
    GET_HIT(mob) = mobs_hps;
    GET_REAL_MAX_HIT(mob) = mobs_hps;
    GET_REAL_STR(mob) = GET_STR(mob);
    GET_REAL_INT(mob) = GET_INT(mob);
    GET_REAL_WIS(mob) = GET_WIS(mob);
    GET_REAL_DEX(mob) = GET_DEX(mob);
    GET_REAL_CON(mob) = GET_CON(mob);
    GET_REAL_CHA(mob) = GET_CHA(mob);
    GET_REAL_SIZE(mob) = GET_SIZE(mob);
    GET_REAL_SPELL_RES(mob) = GET_SPELL_RES(mob);

    /* so far realmode is only for mobiles that shouldn't give xp/gold */
    GET_EXP(mob) = 0;
    GET_GOLD(mob) = 0;
    affect_total(mob);
  }
  else
  {
    /* not realmode, gotta convert hps back to moves */
    GET_MOVE(mob) = mobs_hps;
  }
}
#undef mobs_hps

void medit_autoroll_stats(struct descriptor_data *d)
{
  autoroll_mob(OLC_MOB(d), FALSE, FALSE);
}
