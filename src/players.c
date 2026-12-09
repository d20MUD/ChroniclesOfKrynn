/**************************************************************************
 *  File: players.c                                    Part of LuminariMUD *
 *  Usage: Player loading/saving and utility routines.                     *
 *                                                                         *
 *  All rights reserved.  See license for complete information.            *
 *                                                                         *
 *  Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University *
 *  CircleMUD is based on DikuMUD, Copyright (C) 1990, 1991.               *
 **************************************************************************/

#include "conf.h"
#include "sysdep.h"
#include <inttypes.h>
#include <openssl/evp.h>
#include "legendary_equipment.h"
#include "durable_file.h"
#include "legendary_identity.h"
#include "legendary_store.h"
#include "structs.h"
#include "class_improvements.h"
#include "housing.h"
#include "talents.h"
#include "utils.h"
#include "religion.h"
#include "epic_feats.h"
#include "epic_feats2.h"
#include "epic_feats3.h"
#include "epic_destiny_player.h"
#include "epic_destiny_mysql.h"
#include "race.h"
#include "epic_destiny_runtime.h"
#include "mob_utils.h"
#include "estate.h"
#include "mudlim.h"
#include "epic_magic.h"
#include "db.h"
#include "handler.h"
#include "act.h"
#include "pfdefaults.h"
#include "dg_scripts.h"
#include "comm.h"
#include "interpreter.h"
#include "mysql.h"
#include "genolc.h"     /* for strip_cr */
#include "modify.h"     /* for strip_colors */
#include "config.h"     /* for pclean_criteria[] */
#include "dg_scripts.h" /* To enable saving of player variables to disk */
#include "quest.h"
#include "spells.h"
#include "char_descs.h"
#include "clan.h"
#include "clan_delivery_runtime.h"
#include "clan_persistence.h"
#include "clan_buff_runtime.h"
#include "mud_event.h"
#include "dg_event.h"
#include "craft.h" // crafting (auto craft quest inits)
#include "spell_prep.h"
#include "alchemy.h"
#include "templates.h"
#include "premadebuilds.h"
#include "missions.h"
#include "evolutions.h"
#include "class.h"
#include "bloodlines.h"
#include "blocker_stealth.h"
#include "perks.h"
#include "oasis.h"
#include "crafting_new.h"
#include "resource_system.h"
#include <sys/time.h>

#define LOAD_HIT 0
#define LOAD_PSP 1
#define LOAD_MOVE 2
#define LOAD_STRENGTH 3

#define PT_PNAME(i) (player_table[(i)].name)
#define PT_IDNUM(i) (player_table[(i)].id)
#define PT_LEVEL(i) (player_table[(i)].level)
#define PT_FLAGS(i) (player_table[(i)].flags)
#define PT_LLAST(i) (player_table[(i)].last)
#define PT_PCLAN(i) (player_table[(i)].clan)

/* 'global' vars defined here and used externally */
/** @deprecated Since this file really is basically a functional extension
 * of the database handling in db.c, until the day that the mud is broken
 * down to be less monolithic, I don't see why the following should be defined
 * anywhere but there.
struct player_index_element *player_table = NULL;
int top_of_p_table = 0;
int top_of_p_file = 0;
long top_idnum = 0;
 */

/* local functions */
static void load_dr(FILE *fl, struct char_data *ch);
static void load_events(FILE *fl, struct char_data *ch);
static void load_affects(FILE *fl, struct char_data *ch);
static void load_skills(FILE *fl, struct char_data *ch);
static void load_feats(FILE *fl, struct char_data *ch);
static void load_evolutions(FILE *fl, struct char_data *ch);
static void load_known_evolutions(FILE *fl, struct char_data *ch);
static void load_class_feat_points(FILE *fl, struct char_data *ch);
static void load_epic_class_feat_points(FILE *fl, struct char_data *ch);
static void load_skill_focus(FILE *fl, struct char_data *ch);
static void load_abilities(FILE *fl, struct char_data *ch);
static void load_ability_exp(FILE *fl, struct char_data *ch);
static void load_favored_enemy(FILE *fl, struct char_data *ch);
static void load_favored_terrains(FILE *fl, struct char_data *ch);
static void load_spec_abil(FILE *fl, struct char_data *ch);
static void load_warding(FILE *fl, struct char_data *ch);
static void load_class_level(FILE *fl, struct char_data *ch);
static void load_coord_location(FILE *fl, struct char_data *ch);
static void load_praying(FILE *fl, struct char_data *ch);
static void load_praying_metamagic(FILE *fl, struct char_data *ch);
static void load_prayed(FILE *fl, struct char_data *ch);
static void load_prayed_metamagic(FILE *fl, struct char_data *ch);
static void load_devices(FILE *fl, struct char_data *ch);
static void load_praytimes(FILE *fl, struct char_data *ch);
static void load_quests(FILE *fl, struct char_data *ch);
static void load_failed_dialogue_quests(FILE *fl, struct char_data *ch);
static void load_introductions(FILE *fl, struct char_data *ch);
static void load_HMVS(struct char_data *ch, const char *line, int mode);
static void write_aliases_ascii(FILE *file, struct char_data *ch);
static void read_aliases_ascii(FILE *file, struct char_data *ch, int count);
static void load_bombs(FILE *fl, struct char_data *ch);
static void load_craft_mats_onhand(FILE *fl, struct char_data *ch);
static void load_craft_motes_onhand(FILE *fl, struct char_data *ch);
static void load_judgements(FILE *fl, struct char_data *ch);
// static void load_potions(FILE *fl, struct char_data *ch);
static void load_potions_new(FILE *fl, struct char_data *ch);
static void migrate_potions_to_new_system(struct char_data *ch);
static void consolidate_stored_potions(struct char_data *ch);
static void load_scrolls(FILE *fl, struct char_data *ch);
static void load_wands(FILE *fl, struct char_data *ch);
static void load_staves(FILE *fl, struct char_data *ch);
static void load_discoveries(FILE *fl, struct char_data *ch);
static void load_loremaster_int_array(FILE *fl, int *array, int max);
void load_temp_evolutions(FILE *fl, struct char_data *ch);
void save_char_pets(struct char_data *ch);
static void load_mercies(FILE *fl, struct char_data *ch);
static void load_cruelties(FILE *fl, struct char_data *ch);
static void load_buffs(FILE *fl, struct char_data *ch);
static void load_buff_lists(FILE *fl, struct char_data *ch);
static void load_languages(FILE *fl, struct char_data *ch);
static void load_craft_affects(FILE *fl, struct char_data *ch);
static void load_craft_materials(FILE *fl, struct char_data *ch);
static void load_ammo_craft_settings(struct char_data *ch, const char *line);
static void load_craft_motes(FILE *fl, struct char_data *ch);
static void load_perks(FILE *fl, struct char_data *ch);
static void load_perk_points(FILE *fl, struct char_data *ch);
static void load_perk_toggles(FILE *fl, struct char_data *ch);


// external functions
void autoroll_mob(struct char_data *mob, bool realmode, bool summoned);
bool pet_save_objs(struct char_data *ch, struct char_data *owner, long int pet_idnum);
bool pet_load_objs(struct char_data *ch, struct char_data *owner, long int pet_idnum);

/* New version to build player index for ASCII Player Files. Generate index
 * table for the player file. */
void build_player_index(void)
{
  int rec_count = 0, i, nr;
  FILE *plr_index;
  char index_name[40], line[MEDIUM_STRING] = {'\0'}, bits[64];
  char arg2[80];

  snprintf(index_name, sizeof(index_name), "%s%s", LIB_PLRFILES, INDEX_FILE);
  if (!(plr_index = fopen(index_name, "r")))
  {
    top_of_p_table = -1;
    log("No player index file!  First new char will be IMP!");
    return;
  }

  while (get_line(plr_index, line))
    if (*line != '~')
      rec_count++;
  rewind(plr_index);

  if (rec_count == 0)
  {
    player_table = NULL;
    top_of_p_table = -1;
    return;
  }

  CREATE(player_table, struct player_index_element, rec_count);

  /* Initialize all fields to prevent uninitialized value access */
  for (i = 0; i < rec_count; i++)
  {
    player_table[i].name = NULL;
    player_table[i].id = 0;
    player_table[i].level = 0;
    player_table[i].flags = 0;
    player_table[i].last = 0;
    player_table[i].clan = NO_CLAN;
  }

  for (i = 0; i < rec_count; i++)
  {
    get_line(plr_index, line);
    if ((nr = sscanf(line, "%ld %s %d %s %ld %d", &player_table[i].id, arg2, &player_table[i].level,
                     bits, (long *)&player_table[i].last, &player_table[i].clan)) != 6)
    {
      if ((nr = sscanf(line, "%ld %s %d %s %ld", &player_table[i].id, arg2, &player_table[i].level,
                       bits, (long *)&player_table[i].last)) != 5)
      {
        log("SYSERR: Invalid line in player index (%s)", line);
        continue;
      }
      player_table[i].clan = NO_CLAN;
    }
    CREATE(player_table[i].name, char, strlen(arg2) + 1);
    strcpy(player_table[i].name, arg2);
    player_table[i].flags = asciiflag_conv(bits);
    top_idnum = MAX(top_idnum, player_table[i].id);
  }

  fclose(plr_index);
  top_of_p_file = top_of_p_table = i - 1;
}

/* Create a new entry in the in-memory index table for the player file. If the
 * name already exists, by overwriting a deleted character, then we re-use the
 * old position. */
int create_entry(char *name)
{
  int i, pos;

  if (top_of_p_table == -1)
  { /* no table */
    pos = top_of_p_table = 0;
    CREATE(player_table, struct player_index_element, 1);
  }
  else if ((pos = get_ptable_by_name(name)) == -1)
  { /* new name */
    i = ++top_of_p_table + 1;

    RECREATE(player_table, struct player_index_element, i);
    pos = top_of_p_table;
  }

  CREATE(player_table[pos].name, char, strlen(name) + 1);

  /* copy lowercase equivalent of name to table field */
  for (i = 0; (player_table[pos].name[i] = LOWER(name[i])); i++)
    /* Nothing */;

  /* clear the bitflag and clan in case we have garbage data */
  player_table[pos].flags = 0;
  player_table[pos].clan = NO_CLAN;

  /* Initialize all fields to prevent uninitialized value access */
  player_table[pos].id = 0;
  player_table[pos].level = 0;
  player_table[pos].last = 0;

  return (pos);
}

/* Remove an entry from the in-memory player index table.               *
 * Requires the 'pos' value returned by the get_ptable_by_name function */
void remove_player_from_index(int pos)
{
  int i;

  if (pos < 0 || pos > top_of_p_table)
    return;

  /* We only need to free the name string */
  free(PT_PNAME(pos));

  /* Move every other item in the list down the index */
  for (i = pos + 1; i <= top_of_p_table; i++)
  {
    PT_PNAME(i - 1) = PT_PNAME(i);
    PT_IDNUM(i - 1) = PT_IDNUM(i);
    PT_LEVEL(i - 1) = PT_LEVEL(i);
    PT_FLAGS(i - 1) = PT_FLAGS(i);
    PT_LLAST(i - 1) = PT_LLAST(i);
    PT_PCLAN(i - 1) = PT_PCLAN(i);
  }
  PT_PNAME(top_of_p_table) = NULL;

  /* Reduce the index table counter */
  top_of_p_table--;

  /* And reduce the size of the table */
  if (top_of_p_table >= 0)
    RECREATE(player_table, struct player_index_element, (top_of_p_table + 1));
  else
  {
    free(player_table);
    player_table = NULL;
  }
}

/* This function necessary to save a separate ASCII player index */
void save_player_index(void)
{
  int i = 0;
  char index_name[50] = {'\0'}, bits[64] = {'\0'};
  FILE *index_file;

  snprintf(index_name, sizeof(index_name), "%s%s", LIB_PLRFILES, INDEX_FILE);
  if (!(index_file = fopen(index_name, "w")))
  {
    log("SYSERR: Could not write player index file");
    return;
  }

  for (i = 0; i <= top_of_p_table; i++)
    if (player_table[i].name && *player_table[i].name)
    {
      sprintascii(bits, player_table[i].flags);
      if (player_table[i].clan == NO_CLAN)
      {
        fprintf(index_file, "%ld %s %d %s %ld\n", player_table[i].id, player_table[i].name,
                player_table[i].level, *bits ? bits : "0", (long)player_table[i].last);
      }
      else
      {
        fprintf(index_file, "%ld %s %d %s %ld %d\n", player_table[i].id, player_table[i].name,
                player_table[i].level, *bits ? bits : "0", (long)player_table[i].last,
                player_table[i].clan);
      }
    }
  fprintf(index_file, "~\n");

  fclose(index_file);
}

void free_player_index(void)
{
  int tp;

  if (!player_table)
    return;

  for (tp = 0; tp <= top_of_p_table; tp++)
    if (player_table[tp].name)
      free(player_table[tp].name);

  free(player_table);
  player_table = NULL;
  top_of_p_table = 0;
}

long get_ptable_by_name(const char *name)
{
  int i;

  for (i = 0; i <= top_of_p_table; i++)
    if (!str_cmp(player_table[i].name, name))
      return (i);

  return (-1);
}

long get_id_by_name(const char *name)
{
  int i;

  for (i = 0; i <= top_of_p_table; i++)
    if (!str_cmp(player_table[i].name, name))
      return (player_table[i].id);

  return (-1);
}

char *get_name_by_id(long id)
{
  int i;

  for (i = 0; i <= top_of_p_table; i++)
    if (player_table[i].id == id)
      return (player_table[i].name);

  return (NULL);
}

/* Stuff related to the save/load player system. */

/* New load_char reads ASCII Player Files. Load a char, TRUE if loaded, FALSE
 * if not. */
/* Backward-compatible owner-side record for a re-summonable main eidolon. */
static void load_eidolon_training(struct char_data *ch, const char *line)
{
  int rank, xp, pet_xp=0, skills[5], i, total = 0, fields;
  fields=sscanf(line, "%d %d %d %d %d %d %d %d", &rank, &xp, &pet_xp,
                &skills[0], &skills[1], &skills[2], &skills[3], &skills[4]);
  if (fields==7)
  {
    pet_xp=0;
    if (sscanf(line, "%d %d %d %d %d %d %d", &rank, &xp,
               &skills[0], &skills[1], &skills[2], &skills[3], &skills[4]) != 7)
      return;
  }
  else if (fields!=8)
    return;
  if (pet_xp<0 ||
      rank < 0 || rank > PET_TRAINING_RANK_CAP || xp < 0 ||
      (rank == PET_TRAINING_RANK_CAP ? xp != 0 : xp >= PET_PROGRESSION_XP_PER_STEP * (rank + 1)))
    return;
  for (i = 0; i < PET_TRAINING_SKILLS; i++)
  {
    if (skills[i] < 0 || skills[i] > PET_TRAINING_SKILL_CAP) return;
    total += skills[i];
  }
  if (total > rank) return;
  ch->player_specials->saved.eidolon_training_saved = TRUE;
  ch->player_specials->saved.eidolon_training_rank = rank;
  ch->player_specials->saved.eidolon_training_experience = xp;
  ch->player_specials->saved.eidolon_pet_experience = pet_xp;
  for (i = 0; i < PET_TRAINING_SKILLS; i++)
    ch->player_specials->saved.eidolon_training_skills[i] = skills[i];
}

static void load_called_training(struct char_data *ch, const char *line)
{
  int kind,rank,xp,pet_xp=0,skills[5],i,total=0,fields;
  struct called_companion_training *record;
  fields=sscanf(line,"%d %d %d %d %d %d %d %d %d",&kind,&rank,&xp,&pet_xp,
      &skills[0],&skills[1],&skills[2],&skills[3],&skills[4]);
  if (fields==8)
  {
    /* Older CaTr records have no separate pet XP bank. */
    pet_xp=0;
    if (sscanf(line,"%d %d %d %d %d %d %d %d",&kind,&rank,&xp,
        &skills[0],&skills[1],&skills[2],&skills[3],&skills[4])!=8)
      return;
  }
  else if (fields!=9)
    return;
  if (pet_xp<0 ||
      (kind!=1 && kind!=2 && kind!=3 && kind!=5 && kind!=9) ||
      rank<0 || rank>PET_TRAINING_RANK_CAP || xp<0 ||
      (rank==PET_TRAINING_RANK_CAP ? xp!=0 : xp>=PET_PROGRESSION_XP_PER_STEP*(rank+1))) return;
  for(i=0;i<PET_TRAINING_SKILLS;i++) {
    if(skills[i]<0 || skills[i]>PET_TRAINING_SKILL_CAP) return;
    total+=skills[i];
  }
  if(total>rank) return;
  record=&ch->player_specials->saved.called_training[kind];
  record->saved=true;record->rank=rank;record->experience=xp;record->pet_experience=pet_xp;
  for(i=0;i<PET_TRAINING_SKILLS;i++) record->skills[i]=skills[i];
}

/* Hash the same open file that supplied the character, so a later login
 * migration cannot overwrite changes made after the initial load. */
static bool epic_destiny_digest_loaded_file(FILE *fl,unsigned char digest[32])
{
  EVP_MD_CTX *ctx; unsigned char buf[8192]; unsigned int len=0; size_t n;
  bool ok=false;
  if (!fl || fseek(fl,0,SEEK_SET) || !(ctx=EVP_MD_CTX_new())) return false;
  if (EVP_DigestInit_ex(ctx,EVP_sha256(),NULL)!=1) goto done;
  while ((n=fread(buf,1,sizeof(buf),fl))>0)
    if (EVP_DigestUpdate(ctx,buf,n)!=1) goto done;
  if (ferror(fl) || EVP_DigestFinal_ex(ctx,digest,&len)!=1 || len!=32) goto done;
  ok=true;
done:
  EVP_MD_CTX_free(ctx); return ok;
}

/* Count repeated race grants individually, without reducing below zero. */
bool epic_destiny_remove_legacy_feats(struct char_data *ch, int race)
{
  struct race_feat_assign *grant;
  int count[NUM_FEATS] = {0}, i, feat;
  if (!ch || IS_NPC(ch) || (race != RACE_LICH && race != RACE_VAMPIRE) ||
      GET_REAL_RACE(ch) != race || !race_list[race].featassign_list)
    return false;
  for (grant = race_list[race].featassign_list; grant; grant = grant->next)
  {
    feat = grant->feat_num;
    if (feat < 0 || feat >= NUM_FEATS || count[feat] == INT_MAX) return false;
    ++count[feat];
  }
  for (i = 0; i < NUM_FEATS; ++i)
    if (count[i] && HAS_REAL_FEAT(ch, i) > 0)
      SET_FEAT(ch, i, MAX(0, HAS_REAL_FEAT(ch, i) - count[i]));
  return true;
}

/* Only these prototypes are exclusive to the two vampire summoning powers. */
static int legacy_vampire_summon_limit(int vnum)
{
  if (vnum == MOB_CREATE_VAMPIRE_SPAWN) return 600;
  if (vnum == MOB_CHILDREN_OF_THE_NIGHT_WOLVES ||
      vnum == MOB_CHILDREN_OF_THE_NIGHT_RATS ||
      vnum == MOB_CHILDREN_OF_THE_NIGHT_BATS) return 180;
  return 0;
}

static long legacy_vampire_summon_pulses(int vnum, long prior_pulses)
{
  int limit = legacy_vampire_summon_limit(vnum);
  long maximum;
  if (!limit) return prior_pulses;
  maximum = (long)limit * PASSES_PER_SEC;
  return prior_pulses > 0 && prior_pulses < maximum ? prior_pulses : maximum;
}

/* Claim the absolute expiry before exposing a legacy summon. The pet save is
 * transactional, but may never run after a crash; a relative timer alone would
 * therefore grant the full cap again on each restart. */
static bool legacy_vampire_summon_expiry(MYSQL *db, long pet_id, int vnum,
    long prior_pulses, int64_t now, int64_t *expiry)
{
  char query[512]; MYSQL_RES *result; MYSQL_ROW row; int64_t candidate;
  long pulses;
  if (!db || pet_id <= 0 || !expiry || now <= 0 || prior_pulses < 0 ||
      !legacy_vampire_summon_limit(vnum)) return false;
  pulses=legacy_vampire_summon_pulses(vnum,prior_pulses);
  if (pulses < 0 || now > EPIC_DESTINY_MAX_TIME - pulses/PASSES_PER_SEC) return false;
  candidate=now+pulses/PASSES_PER_SEC;
  snprintf(query,sizeof(query),
      "UPDATE pet_data SET epic_expiry=CASE WHEN epic_expiry>0 AND epic_expiry<%" PRId64
      " THEN epic_expiry ELSE %" PRId64 " END WHERE pet_data_id=%ld AND vnum=%d AND purchased_pet=0 AND pet_dead=0",
      candidate,candidate,pet_id,vnum);
  if (mysql_query(db,query)) return false;
  snprintf(query,sizeof(query),
      "SELECT epic_expiry FROM pet_data WHERE pet_data_id=%ld AND vnum=%d AND purchased_pet=0 AND pet_dead=0",
      pet_id,vnum);
  if (mysql_query(db,query) || !(result=mysql_store_result(db))) return false;
  row=mysql_fetch_row(result);
  if (!row || !row[0]) { mysql_free_result(result); return false; }
  *expiry=(int64_t)atoll(row[0]);
  mysql_free_result(result);
  return *expiry>0 && *expiry<=candidate;
}

/* The old event queue stores time in pulses. Preserve any recorded cooldown,
 * including abilities not yet unlocked at the level-three destination. */
static bool epic_destiny_map_legacy_events(struct char_data *ch,
    const struct epic_destiny_state *prepared,struct epic_destiny_state *mapped)
{
  static const int lich_events[11]={0,0,eLICH_TOUCH,0,eLICH_FEAR,0,eLICH_REJUV,0,0,0,0};
  static const int vampire_events[11]={0,0,eVAMPIREBLOODDRAIN,0,0,eCHILDRENOFTHENIGHT,0,eVAMPIREENERGYDRAIN,0,0,0};
  const int *events=prepared->destiny==DESTINY_LICH ? lich_events : vampire_events;
  bool spent[11]={false}; int64_t expiry[11]={0}; int i;
  struct mud_event_data *event;
  for (i=1;i<=9;++i) {
    long ticks; int64_t seconds;
    if (!events[i]) continue;
    event=char_has_mud_event(ch,events[i]);
    if (!event) {
      /* Legacy Lich events were not saved; even Vampire events can be absent
       * after a crash or a mode-1 save. Their prior use cannot be reconstructed.
       * Conservatively wait one old mud day once, journalled with migration. */
      if (prepared->enrolled_at>EPIC_DESTINY_MAX_TIME-SECS_PER_MUD_DAY) return false;
      spent[i]=true; expiry[i]=prepared->enrolled_at+SECS_PER_MUD_DAY;
      continue;
    }
    if (!event->pEvent || (ticks=event_time(event->pEvent))<0) return false;
    seconds=ticks/PASSES_PER_SEC+(ticks%PASSES_PER_SEC!=0);
    if (seconds>EPIC_DESTINY_MAX_TIME-prepared->enrolled_at) return false;
    spent[i]=true; expiry[i]=prepared->enrolled_at+seconds;
  }
  return epic_destiny_legacy_timers(prepared,prepared->enrolled_at,spent,expiry,mapped);
}

/* Called only after account/character authentication and duplicate checks.
 * SQL retains the exact original file until the checked player save succeeds. */
int epic_destiny_migrate_login(struct char_data *ch)
{
  struct epic_destiny_state prepared, mapped, before;
  struct epic_destiny_earnings *earnings;
  MYSQL_POOL_CONN *connection;
  enum epic_destiny_store_result result;
  char filename[40]; FILE *fl; long size;
  void *data=NULL,*backup=NULL;
  unsigned char current_digest[32]; unsigned int digest_length=0;
  size_t backup_size=0;
  int race, target, journal_source=0, journal_target=0;
  int old_feats[NUM_FEATS], old_hit, old_move, old_psp, old_boosts, old_boost_version;
  bool found=false, complete=false, ok=false;
  uint64_t old_revision;
  if (!ch || IS_NPC(ch) || !ch->player_specials) return -1;
  race=GET_REAL_RACE(ch);
  if (race!=RACE_LICH && race!=RACE_VAMPIRE) {
    /* Award the new grant to characters converted before it was introduced. */
    if (EPIC_DESTINY(ch).migration_version==1 &&
        (race==RACE_HUMAN || race==DL_RACE_HUMAN) &&
        !ch->player_specials->saved.legacy_undead_boost_version) {
      unsigned char digest[32]; FILE *current;
      if (!ch->player_specials->legacy_pfile_digest_valid ||
          !get_filename(filename,sizeof(filename),PLR_FILE,GET_NAME(ch)) ||
          !(current=fopen(filename,"rb"))) return -1;
      ok=epic_destiny_digest_loaded_file(current,digest);
      if (fclose(current)) ok=false;
      if (!ok || memcmp(digest,ch->player_specials->legacy_pfile_digest,sizeof(digest)) ||
          GET_BOOSTS(ch)>UCHAR_MAX-2) return -1;
      old_boosts=GET_BOOSTS(ch);
      if (EPIC_DESTINY(ch).migration_race==RACE_VAMPIRE &&
          (IS_WILDSHAPED(ch) || IS_MORPHED(ch)) &&
          (GET_DISGUISE_RACE(ch)==RACE_WOLF || GET_DISGUISE_RACE(ch)==RACE_BAT)) {
        ch->destiny_form=1;
        wildshape_return(ch);
      }
      GET_BOOSTS(ch)=old_boosts+2;
      ch->player_specials->saved.legacy_undead_boost_version=1;
      if (!save_char_checked(ch,0)) {
        GET_BOOSTS(ch)=old_boosts;
        ch->player_specials->saved.legacy_undead_boost_version=0;
        return -1;
      }
      ok=true;
    }
    if (EPIC_DESTINY(ch).migration_version==1 &&
        (race==RACE_HUMAN || race==DL_RACE_HUMAN) && mysql_available &&
        (connection=mysql_pool_acquire())) {
      epic_destiny_mysql_migration_complete(connection->conn,GET_IDNUM(ch),
          EPIC_DESTINY(ch).migration_race,race,ch->player_specials->destiny_revision);
      mysql_pool_release(connection);
    }
    return ok ? 2 : 0;
  }
#ifdef CAMPAIGN_DL
  target=DL_RACE_HUMAN;
#else
  target=RACE_HUMAN;
#endif
  if (!get_filename(filename,sizeof(filename),PLR_FILE,GET_NAME(ch)) || !(fl=fopen(filename,"rb"))) return -1;
  if (fseek(fl,0,SEEK_END) || (size=ftell(fl))<=0 || size>4*1024*1024 || fseek(fl,0,SEEK_SET) ||
      !(data=malloc((size_t)size))) { fclose(fl); return -1; }
  if (fread(data,1,(size_t)size,fl)!=(size_t)size) { fclose(fl); free(data); return -1; }
  if (fclose(fl)) { free(data); return -1; }
  if (!ch->player_specials->legacy_pfile_digest_valid ||
      EVP_Digest(data,(size_t)size,current_digest,&digest_length,EVP_sha256(),NULL)!=1 ||
      digest_length!=sizeof(current_digest) ||
      memcmp(current_digest,ch->player_specials->legacy_pfile_digest,sizeof(current_digest))) {
    free(data); return -1;
  }
  if (!mysql_available || !(connection=mysql_pool_acquire())) { free(data); return -1; }
  before=EPIC_DESTINY(ch); old_revision=ch->player_specials->destiny_revision;
  earnings=&ch->player_specials->saved.destiny_earnings;
  if (!epic_destiny_mysql_migration_read(connection->conn,GET_IDNUM(ch),&found,&journal_source,
      &journal_target,&complete,&backup,&backup_size)) goto done;
  if (found) {
    if (journal_source!=race || journal_target!=target || complete || backup_size!=(size_t)size ||
        memcmp(backup,data,backup_size) || before.migration_version!=1 || before.migration_race!=race ||
        before.migration_credit!=EPIC_DESTINY_LEGACY_XP || before.xp!=EPIC_DESTINY_LEGACY_XP ||
        before.destiny!=(race==RACE_LICH ? DESTINY_LICH : DESTINY_VAMPIRE)) goto done;
  } else {
    if (!epic_destiny_prepare_legacy(&before,race,GET_LEVEL(ch),time(NULL),&prepared) ||
        !epic_destiny_map_legacy_events(ch,&prepared,&mapped)) goto done;
    prepared=mapped;
  }
  old_boosts=GET_BOOSTS(ch); old_boost_version=ch->player_specials->saved.legacy_undead_boost_version;
  if (old_boost_version || old_boosts > UCHAR_MAX-2) goto done;
  memcpy(old_feats,ch->char_specials.saved.feats,sizeof(old_feats));
  if (!epic_destiny_remove_legacy_feats(ch,race)) goto done;
  if (!found) {
    result=epic_destiny_mysql_migration_begin(connection->conn,GET_IDNUM(ch),&EPIC_DESTINY(ch),
        &prepared,earnings,&ch->player_specials->destiny_revision,target,data,(size_t)size);
    if (result!=DESTINY_STORE_COMMITTED && result!=DESTINY_STORE_DUPLICATE) {
      memcpy(ch->char_specials.saved.feats,old_feats,sizeof(old_feats)); goto done;
    }
  }
  mysql_pool_release(connection); connection=NULL;
  old_hit=GET_HIT(ch); old_move=GET_MOVE(ch); old_psp=GET_PSP(ch);
  /* The old form did not record whether it came from vampire, druid or
   * polymorph. The migration explicitly ends wolf/bat forms in all cases. */
  if (race==RACE_VAMPIRE && (IS_WILDSHAPED(ch) || IS_MORPHED(ch)) &&
      (GET_DISGUISE_RACE(ch)==RACE_WOLF || GET_DISGUISE_RACE(ch)==RACE_BAT)) {
    ch->destiny_form=1; /* Suppress wildshape_return's independent save. */
    wildshape_return(ch);
  }
  GET_REAL_RACE(ch)=target;
  GET_BOOSTS(ch)=old_boosts+2;
  ch->player_specials->saved.legacy_undead_boost_version=1;
  affect_total(ch);
  GET_HIT(ch)=MIN(old_hit,GET_MAX_HIT(ch)); GET_MOVE(ch)=MIN(old_move,GET_MAX_MOVE(ch));
  GET_PSP(ch)=MIN(old_psp,GET_MAX_PSP(ch));
  if (!save_char_checked(ch,0)) {
    GET_REAL_RACE(ch)=race; GET_BOOSTS(ch)=old_boosts;
    ch->player_specials->saved.legacy_undead_boost_version=old_boost_version;
    memcpy(ch->char_specials.saved.feats,old_feats,sizeof(old_feats));
    EPIC_DESTINY(ch)=before; ch->player_specials->destiny_revision=old_revision;
    affect_total(ch); GET_HIT(ch)=old_hit; GET_MOVE(ch)=old_move; GET_PSP(ch)=old_psp;
    goto done;
  }
  ok=true;
  if ((connection=mysql_pool_acquire())) {
    if (!epic_destiny_mysql_migration_complete(connection->conn,GET_IDNUM(ch),race,target,
        ch->player_specials->destiny_revision))
      log("SYSERR: Destiny migration acknowledgement pending for %s",GET_NAME(ch));
  } else
    log("SYSERR: Destiny migration acknowledgement pending for %s",GET_NAME(ch));
done:
  if (connection) mysql_pool_release(connection);
  free(backup); free(data);
  return ok ? 1 : -1;
}

int load_char(const char *name, struct char_data *ch)
{
  bool destiny_seen = false, earnings_seen = false, destiny_feat_seen = false, destiny_ack_seen = false, destiny_slot_ack_seen = false, destiny_slot_class_seen = false, destiny_slot_mask_seen = false;
  bool destiny_picks_seen[DESTINY_FEAT_PICKS] = {false};
  char destiny_error[160];
  int id, i, j;
  FILE *fl;
  char filename[40];
  char buf[128], buf2[128], line[MAX_INPUT_LENGTH + 1], tag[6];
  char f1[128], f2[128], f3[128], f4[128];
  trig_data *t = NULL;
  trig_rnum t_rnum = NOTHING;

  if ((id = get_ptable_by_name(name)) < 0)
    return (-1);
  else
  {
    if (!get_filename(filename, sizeof(filename), PLR_FILE, player_table[id].name))
      return (-1);
    if (!(fl = fopen(filename, "r")))
    {
      mudlog(NRM, LVL_STAFF, TRUE, "SYSERR: Couldn't open player file %s", filename);
      return (-1);
    }

    epic_destiny_init(&EPIC_DESTINY(ch));
    memset(&DESTINY_EARN(ch),0,sizeof(DESTINY_EARN(ch)));
    ch->player_specials->destiny_flush_busy = false;
    ch->player_specials->destiny_revision = 0;
    ch->player_specials->destiny_sql_uncertain = false;
    ch->player_specials->destiny_respec_pending=false;
    ch->player_specials->destiny_archmage_slot_pending=false;
    ch->player_specials->destiny_archmage_slot_ready=false;
    ch->player_specials->destiny_load_failed = false;
    ch->player_specials->legacy_pfile_digest_valid = false;

    /* Character initializations. Necessary to keep some things straight. */
    religion_clear_confirmation(ch);
    ch->player_specials->saved.religion_devote_after = 0;
    ch->player_specials->saved.religion_hospitality_after = 0;
    ch->player_specials->saved.religion_channel_off = false;
    memset(ch->player_specials->saved.religion_standing, 0,
           sizeof(ch->player_specials->saved.religion_standing));
    memset(ch->player_specials->clan_objective_pending,0,sizeof(ch->player_specials->clan_objective_pending));
    ch->affected = NULL;
    GET_PREFERRED_AMMO(ch) = 0;
    GET_HOOPAK_MODE(ch) = HOOPAK_MODE_HYBRID;
    ch->player_specials->saved.oracle_mystery = 0;
    ch->player_specials->saved.oracle_curse = 0;
    ch->player_specials->saved.oracle_curse_ready = 0;
    ch->player_specials->saved.oracle_weapon_family = 0;
    ch->player_specials->saved.oracle_waves_day = 0;
    memset(ch->player_specials->saved.oracle_waves_uses, 0, sizeof(ch->player_specials->saved.oracle_waves_uses));
    ch->player_specials->saved.oracle_stone_day = 0;
    memset(ch->player_specials->saved.oracle_stone_uses, 0, sizeof(ch->player_specials->saved.oracle_stone_uses));
    ch->player_specials->saved.oracle_nature_day = 0;
    memset(ch->player_specials->saved.oracle_nature_uses, 0, sizeof(ch->player_specials->saved.oracle_nature_uses));
    ch->player_specials->saved.oracle_heavens_day = 0;
    memset(ch->player_specials->saved.oracle_heavens_uses, 0,
           sizeof(ch->player_specials->saved.oracle_heavens_uses));
    ch->player_specials->saved.oracle_flame_day = 0;
    memset(ch->player_specials->saved.oracle_flame_uses, 0,
           sizeof(ch->player_specials->saved.oracle_flame_uses));
    ch->player_specials->saved.oracle_bones_day = 0;
    memset(ch->player_specials->saved.oracle_bones_uses, 0,
           sizeof(ch->player_specials->saved.oracle_bones_uses));
    ch->player_specials->saved.oracle_life_day = 0;
    memset(ch->player_specials->saved.oracle_life_uses, 0,
           sizeof(ch->player_specials->saved.oracle_life_uses));
    ch->player_specials->saved.oracle_battle_day = 0;
    memset(ch->player_specials->saved.oracle_battle_uses, 0,
           sizeof(ch->player_specials->saved.oracle_battle_uses));
    memset(ch->player_specials->saved.oracle_revelations, 0,
           sizeof(ch->player_specials->saved.oracle_revelations));
    ch->player_specials->saved.ammo_enhancement_mote = 0;
    GET_CRAFT(ch).ammo_job_enhancement_mote = 0;
    GET_CRAFT(ch).ammo_job_remaining = 0;
    memset(ch->player_specials->saved.ammo_craft_settings, 0, sizeof(ch->player_specials->saved.ammo_craft_settings));
    for (i = 0; i < MAX_CLASSES; i++)
    {
      CLASS_LEVEL(ch, i) = 0;
      GET_SPEC_ABIL(ch, i) = 0;
    }
    for (i = 0; i < MAX_ENEMIES; i++)
      GET_FAVORED_ENEMY(ch, i) = 0;
    for (i = 0; i < MAX_ENEMIES; i++)
      GET_FAVORED_TERRAINS(ch, i) = -1;
    GET_FAVORED_TERRAIN(ch) = -1;
    GET_FAVORED_TERRAIN_RESET(ch) = 0;
    for (i = 0; i < MAX_WARDING; i++)
      GET_WARDING(ch, i) = 0;
    for (i = 1; i < MAX_SKILLS; i++)
      GET_SKILL(ch, i) = 0;
    for (i = 1; i <= MAX_ABILITIES; i++)
    {
      GET_ABILITY(ch, i) = 0;
      GET_CRAFT_SKILL_EXP(ch, i) = 0;
    }
    for (i = 0; i < NUM_FEATS; i++)
      SET_FEAT(ch, i, 0);
    memset(&EPIC_CHOICES(ch), 0, sizeof(EPIC_CHOICES(ch)));
    memset(&EPIC_TIMERS(ch), 0, sizeof(EPIC_TIMERS(ch)));
    memset(&EPIC_SECOND(ch), 0, sizeof(EPIC_SECOND(ch)));
    memset(&EPIC_THIRD(ch),0,sizeof(EPIC_THIRD(ch)));
    memset(ch->char_specials.saved.practiced_spellcaster_classes, 0,
           sizeof(ch->char_specials.saved.practiced_spellcaster_classes));
    for (i = 0; i < (END_GENERAL_ABILITIES + 1); i++)
      for (j = 0; j < NUM_SKFEATS; j++)
        ch->player_specials->saved.skill_focus[i][j] = 0;
    for (i = 0; i < NUM_CFEATS; i++)
      for (j = 0; j < FT_ARRAY_MAX; j++)
        ch->char_specials.saved.combat_feats[i][j] = 0;

    for (i = 0; i < NUM_SFEATS; i++)
      ch->char_specials.saved.school_feats[i] = 0;

    ch->char_specials.post_combat_exp = ch->char_specials.post_combat_gold =
        ch->char_specials.post_combat_account_exp = 0;

    BLASTING(ch) = FALSE;

    for (i = 0; i < NUM_CLASSES; i++)
    {
      GET_CLASS_FEATS(ch, i) = 0;
      GET_EPIC_CLASS_FEATS(ch, i) = 0;
    }
    GET_HOMETOWN(ch) = 0;
    GET_FEAT_POINTS(ch) = 0;
    GET_EPIC_FEAT_POINTS(ch) = 0;
    ch->player_specials->saved.destiny_feats_spent = 0;
    memset(ch->player_specials->saved.destiny_feat_picks,0,sizeof(ch->player_specials->saved.destiny_feat_picks));
    ch->player_specials->saved.destiny_respec_ack=0;
    ch->player_specials->saved.destiny_archmage_slot_ack=0;
    ch->player_specials->saved.destiny_archmage_slot_class=0;
    ch->player_specials->saved.destiny_archmage_slot_mask=0;
    destroy_spell_prep_queue(ch);
    destroy_innate_magic_queue(ch);
    destroy_spell_collection(ch);
    destroy_known_spells(ch);
    GET_CH_AGE(ch) = 0;
    ch->player_specials->saved.character_age_saved = false;
    GET_REAL_SIZE(ch) = PFDEF_SIZE;
    IS_MORPHED(ch) = PFDEF_MORPHED;
    GET_SEX(ch) = PFDEF_SEX;
    GET_CLASS(ch) = PFDEF_CLASS;
    GET_LEVEL(ch) = PFDEF_LEVEL;
    GET_HEIGHT(ch) = PFDEF_HEIGHT;
    GET_WEIGHT(ch) = PFDEF_WEIGHT;
    GET_ALIGNMENT(ch) = PFDEF_ALIGNMENT;
    for (i = 0; i < NUM_OF_SAVING_THROWS; i++)
      GET_REAL_SAVE(ch, i) = PFDEF_SAVETHROW;
    for (i = 0; i < NUM_DAM_TYPES; i++)
      GET_REAL_RESISTANCES(ch, i) = PFDEF_RESISTANCES;
    GET_LOADROOM(ch) = PFDEF_LOADROOM;
    GET_INVIS_LEV(ch) = PFDEF_INVISLEV;
    GET_FREEZE_LEV(ch) = PFDEF_FREEZELEV;
    GET_WIMP_LEV(ch) = PFDEF_WIMPLEV;
    GET_COND(ch, HUNGER) = PFDEF_HUNGER;
    GET_COND(ch, THIRST) = PFDEF_THIRST;
    GET_COND(ch, DRUNK) = PFDEF_DRUNK;
    GET_BAD_PWS(ch) = PFDEF_BADPWS;
    GET_PRACTICES(ch) = PFDEF_PRACTICES;
    GET_TRAINS(ch) = PFDEF_TRAINS;
    GET_BOOSTS(ch) = PFDEF_BOOSTS;
    ch->player_specials->saved.legacy_undead_boost_version = 0;
    GET_SPECIALTY_SCHOOL(ch) = PFDEF_SPECIALTY_SCHOOL;
    GET_PREFERRED_ARCANE(ch) = PFDEF_PREFERRED_ARCANE;
    GET_PREFERRED_DIVINE(ch) = PFDEF_PREFERRED_DIVINE;
    GET_PREFERRED_MARTIAL(ch) = PFDEF_PREFERRED_MARTIAL;
    GET_1ST_RESTRICTED_SCHOOL(ch) = PFDEF_RESTRICTED_SCHOOL_1;
    GET_2ND_RESTRICTED_SCHOOL(ch) = PFDEF_RESTRICTED_SCHOOL_2;
    GET_1ST_DOMAIN(ch) = PFDEF_DOMAIN_1;
    GET_2ND_DOMAIN(ch) = PFDEF_DOMAIN_2;
    GET_GOLD(ch) = PFDEF_GOLD;
    GET_BANK_GOLD(ch) = PFDEF_BANK;
    GET_EXP(ch) = PFDEF_EXP;
    GET_REAL_HITROLL(ch) = PFDEF_HITROLL;
    GET_REAL_DAMROLL(ch) = PFDEF_DAMROLL;
    GET_REAL_AC(ch) = PFDEF_AC;
    ch->real_abils.str_add = PFDEF_STRADD;
    GET_REAL_STR(ch) = PFDEF_STR;
    GET_REAL_CON(ch) = PFDEF_CON;
    GET_REAL_DEX(ch) = PFDEF_DEX;
    GET_REAL_INT(ch) = PFDEF_INT;
    GET_REAL_WIS(ch) = PFDEF_WIS;
    GET_REAL_CHA(ch) = PFDEF_CHA;
    GET_DR_MOD(ch) = 0;
    GET_HIT(ch) = PFDEF_HIT;
    GET_REAL_MAX_HIT(ch) = PFDEF_MAXHIT;
    GET_PSP(ch) = PFDEF_PSP;
    GET_REAL_MAX_PSP(ch) = PFDEF_MAXPSP;
    GET_MOVE(ch) = PFDEF_MOVE;
    GET_REAL_SPELL_RES(ch) = PFDEF_SPELL_RES;
    GET_REAL_MAX_MOVE(ch) = PFDEF_MAXMOVE;
    GET_OLC_ZONE(ch) = PFDEF_OLC;
    GET_PAGE_LENGTH(ch) = PFDEF_PAGELENGTH;
    GET_SCREEN_WIDTH(ch) = PFDEF_SCREENWIDTH;
    GET_ALIASES(ch) = NULL;
    SITTING(ch) = NULL;
    NEXT_SITTING(ch) = NULL;
    GET_QUESTPOINTS(ch) = PFDEF_QUESTPOINTS;
    GET_FIGHT_TO_THE_DEATH_COOLDOWN(ch) = 0;
    GET_DRAGON_BOND_TYPE(ch) = 0;
    GET_DRAGON_RIDER_DRAGON_TYPE(ch) = 0;
    GET_FORAGE_COOLDOWN(ch) = 0;
    GET_RETAINER_COOLDOWN(ch) = 0;
    GET_SCROUNGE_COOLDOWN(ch) = 0;
    GET_SPIRITUAL_WEAPON_COOLDOWN(ch) = 0;
    GET_IRRESISTIBLE_MAGIC_COOLDOWN(ch) = 0;
    GET_QUICK_CAST_COOLDOWN(ch) = 0;
    GET_SPELL_RECALL_COOLDOWN(ch) = 0;
    GET_COSMIC_AWARENESS_COOLDOWN(ch) = 0;
    GET_EPIC_SPELL_CASTS(ch) = -1;
    GET_EPIC_PREPARATION_CASTS(ch) = -1;
    GET_EPIC_PREPARATION_REGEN_TIMER(ch) = 0;
    GET_EPIC_SPELL_REGEN_TIMER(ch) = 0;
    GET_BONUS_DOMAIN_SLOTS_USED(ch) = 0;
    GET_BONUS_DOMAIN_REGEN_TIMER(ch) = 0;
    GET_BONUS_SLOTS_USED(ch) = 0;
    GET_BONUS_SLOTS_REGEN_TIMER(ch) = 0;
    GET_WARLOCK_BOOK_SPELL(ch, 0) = 0;
    GET_WARLOCK_BOOK_SPELL(ch, 1) = 0;
    GET_WARLOCK_BOOK_COOLDOWN(ch, 0) = 0;
    GET_WARLOCK_BOOK_COOLDOWN(ch, 1) = 0;
    GET_WARLOCK_WHISPERS_COOLDOWN(ch) = 0;
    GET_WARLOCK_CHAINS_COOLDOWN(ch) = 0;
    GET_WARLOCK_VISIONS_COOLDOWN(ch) = 0;
    GET_WARLOCK_WITCH_CONCENTRATION_COOLDOWN(ch) = 0;
    GET_PVP_TIMER(ch) = 0;
    GET_QUIT_SURVEY_DONE(ch) = FALSE;
    ch->player_specials->saved.last_device_recharge = 0;
    ch->player_specials->saved.flash_insight_cooldown = 0;
    ch->player_specials->saved.emergency_infusion_cooldown = 0;
    ch->player_specials->saved.flash_insight_bonus = 0;
    ch->player_specials->saved.flash_insight_expires = 0;
    ch->player_specials->saved.flash_insight_survival_only = FALSE;
    ch->player_specials->saved.aegis_protocol_cooldown = 0;
    ch->player_specials->saved.soulbound_infusion_cooldown = 0;
    ch->player_specials->saved.siege_frame_slam_cooldown = 0;
    ch->player_specials->saved.omni_forge_commander_cooldown = 0;
    ch->player_specials->saved.omni_forge_free_command = FALSE;

    for (i = 0; i < MAX_CURRENT_QUESTS; i++)
    { /* loop through all the character's quest slots */
      GET_QUEST_COUNTER(ch, i) = PFDEF_QUESTCOUNT;
      GET_QUEST(ch, i) = PFDEF_CURRQUEST;
    }

    GET_IMM_TITLE(ch) = NULL;
    ch->player.goals = NULL;
    ch->player.personality = NULL;
    ch->player.ideals = NULL;
    ch->player.bonds = NULL;
    ch->player.flaws = NULL;
    GET_HP_REGEN(ch) = 0;
    GET_MV_REGEN(ch) = 0;
    GET_PSP_REGEN(ch) = 0;
    GET_ENCUMBRANCE_MOD(ch) = 0;
    GET_FAST_HEALING_MOD(ch) = 0;
    GET_ELDRITCH_ESSENCE(ch) = -1;
    GET_ELDRITCH_SHAPE(ch) = -1;
    GET_NUM_QUESTS(ch) = PFDEF_COMPQUESTS;
    GET_LAST_MOTD(ch) = PFDEF_LASTMOTD;
    GET_LAST_NEWS(ch) = PFDEF_LASTNEWS;
    GET_REAL_RACE(ch) = PFDEF_RACE;
    GET_AUTOCQUEST_VNUM(ch) = PFDEF_AUTOCQUEST_VNUM;
    GET_AUTOCQUEST_MAKENUM(ch) = PFDEF_AUTOCQUEST_MAKENUM;
    GET_AUTOCQUEST_QP(ch) = PFDEF_AUTOCQUEST_QP;
    GET_AUTOCQUEST_EXP(ch) = PFDEF_AUTOCQUEST_EXP;
    GET_AUTOCQUEST_GOLD(ch) = PFDEF_AUTOCQUEST_GOLD;
    GET_AUTOCQUEST_DESC(ch) = NULL;
    GET_AUTOCQUEST_MATERIAL(ch) = PFDEF_AUTOCQUEST_MATERIAL;
    GET_CURRENT_MISSION(ch) = 0;
    GET_CURRENT_MISSION_ROOM(ch) = 0;
    GET_MISSION_CREDITS(ch) = 0;
    GET_MISSION_STANDING(ch) = 0;
    GET_MISSION_FACTION(ch) = 0;
    GET_MISSION_REP(ch) = 0;
    GET_MISSION_EXP(ch) = 0;
    GET_MISSION_COOLDOWN(ch) = 0;
    GET_MISSION_DIFFICULTY(ch) = 0;
    GET_MISSION_NPC_NAME_NUM(ch) = 0;
    GET_FACTION_STANDING(ch, FACTION_ADVENTURERS) = 0;
    GET_SALVATION_ROOM(ch) = NOWHERE;
    GET_SALVATION_NAME(ch) = NULL;
    GUARDING(ch) = NULL;
    GET_TOTAL_AOO(ch) = 0;
    GET_ACCOUNT_NAME(ch) = NULL;
    LEVELUP(ch) = NULL;
    CNDNSD(ch) = NULL;
    GET_DR(ch) = NULL;
    GET_WALKTO_LOC(ch) = 0;
    GET_WALKTO_CONFIRM(ch) = NULL;
    GET_WALKTO_PENDING_ROOM(ch) = NOWHERE;
    GET_WALKTO_PENDING_QUEST_INDEX(ch) = -1;
    GET_WALKTO_DEST_LABEL(ch)[0] = '\0';
    GET_TEMPLATE(ch) = PFDEF_TEMPLATE;
    GET_BACKGROUND(ch) = 0;
    GET_PREMADE_BUILD_CLASS(ch) = PFDEF_PREMADE_BUILD;
    init_spell_prep_queue(ch);
    init_innate_magic_queue(ch);
    init_collection_queue(ch);
    init_known_spells(ch);
    reset_current_craft(ch, NULL, false, false);

    /* Initialize crafting specializations */
    GET_CRAFT(ch).craft_specialization[0] = -1;
    GET_CRAFT(ch).craft_specialization[1] = -1;

    free_disguise_observations(ch);
    memset(&COSMETIC_DISGUISE(ch), 0, sizeof(COSMETIC_DISGUISE(ch)));
    ch->player_specials->saved.alter_self_active = FALSE;
    ALTER_SELF_RACE(ch) = 0;
    ch->player_specials->saved.disguise_generation = 0;

    /* Initialize introduction list */
    for (i = 0; i < MAX_INTROS; i++)
      ch->player_specials->saved.intro_list[i] = NULL;
    for (i = 0; i < NUM_CRAFT_MOTES; i++)
      GET_CRAFT_MOTES(ch, i) = 0;
    for (i = 0; i < NUM_CRAFT_MATS; i++)
      GET_CRAFT_MAT(ch, i) = 0;
    GET_DIPTIMER(ch) = PFDEF_DIPTIMER;
    GET_CLAN(ch) = PFDEF_CLAN;
    GET_CLANRANK(ch) = PFDEF_CLANRANK;
    GET_CLANPOINTS(ch) = PFDEF_CLANPOINTS;
    GET_DISGUISE_RACE(ch) = PFDEF_RACE;
    GET_DISGUISE_STR(ch) = 0;
    GET_DISGUISE_CON(ch) = 0;
    GET_DISGUISE_DEX(ch) = 0;
    GET_DISGUISE_AC(ch) = 0;
    EFREETI_MAGIC_USES(ch) = 0;
    EFREETI_MAGIC_TIMER(ch) = 0;
    LAUGHING_TOUCH_USES(ch) = 0;
    LAUGHING_TOUCH_TIMER(ch) = 0;
    FLEETING_GLANCE_USES(ch) = 0;
    FLEETING_GLANCE_TIMER(ch) = 0;
    FEY_SHADOW_WALK_USES(ch) = 0;
    FEY_SHADOW_WALK_TIMER(ch) = 0;
    DRAGON_MAGIC_USES(ch) = 0;
    DRAGON_MAGIC_TIMER(ch) = 0;
    IS_CASTING(ch) = 0;
    CASTING_TIME(ch) = 0;
    CASTING_TCH(ch) = NULL;
    CASTING_TOBJ(ch) = NULL;
    CASTING_SPELLNUM(ch) = 0;
    CASTING_METAMAGIC(ch) = 0;
    CASTING_CLASS(ch) = 0;
    GET_KAPAK_SALIVA_HEALING_COOLDOWN(ch) = 0;
    memset(ch->player_specials->saved.buff_abilities, 0,
           sizeof(ch->player_specials->saved.buff_abilities));
    GET_BUFF_LIST(ch) = 0;
    GET_BUFF_TARGET(ch) = NULL;
    GET_BUFF_TIMER(ch) = 0;
    GET_LAST_ROOM(ch) = 0;
    GET_CURRENT_BUFF_SLOT(ch) = 0;
    IS_BUFFING(ch) = false;
    for (i = 0; i < MAX_PERFORMANCE_VARS; i++)
      GET_PERFORMANCE_VAR(ch, i) = 0;
    GET_PERFORMING(ch) = -1; /* 0 is an actual performance */
    PIXIE_DUST_USES(ch) = 0;
    PIXIE_DUST_TIMER(ch) = 0;
    GRAVE_TOUCH_USES(ch) = PFDEF_GRAVE_TOUCH_USES;
    GRAVE_TOUCH_TIMER(ch) = PFDEF_GRAVE_TOUCH_TIMER;
    GRASP_OF_THE_DEAD_USES(ch) = PFDEF_GRASP_OF_THE_DEAD_USES;
    GRASP_OF_THE_DEAD_TIMER(ch) = PFDEF_GRASP_OF_THE_DEAD_TIMER;
    INCORPOREAL_FORM_USES(ch) = PFDEF_INCORPOREAL_FORM_USES;
    INCORPOREAL_FORM_TIMER(ch) = 0;
    HAS_SET_STATS_STUDY(ch) = PFDEF_HAS_SET_STATS_STUDY;
    GET_BLOODLINE_SUBTYPE(ch) = PFDEF_SORC_BLOODLINE_SUBTYPE;
    NEW_ARCANA_SLOT(ch, 0) = NEW_ARCANA_SLOT(ch, 1) = NEW_ARCANA_SLOT(ch, 2) =
        NEW_ARCANA_SLOT(ch, 3) = 0;
    for (i = 0; i < NUM_CLASSES; i++)
      GET_LOREMASTER_ENTRY_CLASS(ch, i) = 0;
    for (i = 0; i < MAX_LOREMASTER_LEVELS; i++)
      GET_LOREMASTER_CASTER_CLASS(ch, i) = CLASS_UNDEFINED;
    for (i = 0; i < NUM_LOREMASTER_SECRETS; i++)
      KNOWS_LOREMASTER_SECRET(ch, i) = 0;
    GET_LOREMASTER_INSTANT_MASTERY_SKILL(ch) = -1;
    GET_LOREMASTER_APPLICABLE_KNOWLEDGE_FEAT(ch) = FEAT_UNDEFINED;
    GET_LOREMASTER_NEWFOUND_CLASS(ch) = CLASS_UNDEFINED;
    GET_LOREMASTER_MORE_NEWFOUND_CLASS(ch) = CLASS_UNDEFINED;
    GET_DRAGONBORN_ANCESTRY(ch) = 0;
    HIGH_ELF_CANTRIP(ch) = 0;
    for (i = 0; i < AF_ARRAY_MAX; i++)
      AFF_FLAGS(ch)[i] = PFDEF_AFFFLAGS;
    for (i = 0; i < PM_ARRAY_MAX; i++)
      PLR_FLAGS(ch)[i] = PFDEF_PLRFLAGS;
    for (i = 0; i < PR_ARRAY_MAX; i++)
      PRF_FLAGS(ch)[i] = PFDEF_PREFFLAGS;
    for (i = 0; i < NUM_EVOLUTIONS; i++)
    {
      HAS_REAL_EVOLUTION(ch, i) = 0;
      HAS_TEMP_EVOLUTION(ch, i) = 0;
      KNOWS_EVOLUTION(ch, i) = 0;
    }
    GET_EIDOLON_BASE_FORM(ch) = 0;
    CALL_EIDOLON_COOLDOWN(ch) = 0;
    MERGE_FORMS_TIMER(ch) = 0;
    for (i = 0; i < MAX_BOMBS_ALLOWED; i++)
      GET_BOMB(ch, i) = 0;
    for (i = 0; i < NUM_ALC_DISCOVERIES; i++)
      KNOWS_DISCOVERY(ch, i) = 0;
    GET_GRAND_DISCOVERY(ch) = 0;
    for (i = 0; i < NUM_PALADIN_MERCIES; i++)
      KNOWS_MERCY(ch, i) = 0;
    for (i = 0; i < STAFF_RAN_EVENTS_VAR; i++)
      STAFFRAN_PVAR(ch, i) = PFDEF_STAFFRAN_EVENT_VAR;
    GET_PSIONIC_ENERGY_TYPE(ch) = PFDEF_PSIONIC_ENERGY_TYPE;
    GET_DEITY(ch) = 0;
    for (i = 0; i < NUM_BLACKGUARD_CRUELTIES; i++)
      KNOWS_CRUELTY(ch, i) = 0;
    ch->player_specials->saved.active_fiendish_boons = 0;
    ch->player_specials->saved.channel_energy_type = 0;

    /* Initialize golem crafting info */
    ch->char_specials.saved.golem_appearance = 0;
    ch->char_specials.saved.golem_stored_type = GOLEM_TYPE_NONE;
    ch->char_specials.saved.golem_stored_size = GOLEM_SIZE_SMALL;
    ch->char_specials.saved.golem_stored_hp = 0;
    ch->char_specials.saved.golem_recall_cooldown = 0;
    ch->char_specials.saved.golem_directive = GOLEM_DIRECTIVE_NONE;

    for (i = 0; i < NUM_LANGUAGES; i++)
      ch->player_specials->saved.languages_known[i] = 0;
    SPEAKING(ch) = LANG_COMMON;
    GET_REGION(ch) = REGION_NONE;

    NECROMANCER_CAST_TYPE(ch) = 0;

    GET_PC_DESCRIPTOR_1(ch) = 0;
    GET_PC_ADJECTIVE_1(ch) = 0;
    GET_PC_DESCRIPTOR_2(ch) = 0;
    GET_PC_ADJECTIVE_2(ch) = 0;

    GET_EIDOLON_LONG_DESCRIPTION(ch) = NULL;
    GET_EIDOLON_SHORT_DESCRIPTION(ch) = NULL;

    VITAL_STRIKING(ch) = FALSE;

    for (i = 0; i < MAX_BAGS; i++)
    {
      GET_BAG_NAME(ch, i) = NULL;
    }

    GET_ARCANE_MARK(ch) = NULL;

    for (i = 0; i < 100; i++)
    {
      ch->player_specials->saved.failed_dialogue_quests[i] = 0;
    }

    ch->sticky_bomb[0] = 0;
    ch->sticky_bomb[1] = 0;
    ch->sticky_bomb[2] = 0;
    ch->mission_owner = 0;
    ch->dead = 0;
    ch->confuser_idnum = 0;
    ch->preserve_organs_procced = 0;
    ch->mute_equip_messages = 0;

    GET_HOLY_WEAPON_TYPE(ch) = PFDEF_HOLY_WEAPON_TYPE;
    for (i = 0; i < MAX_SPELLS; i++)
    {
      STORED_POTIONS(ch, i) = STORED_SCROLLS(ch, i) = STORED_WANDS(ch, i) = STORED_STAVES(ch, i) = 0;
    }

    /* finished inits, start loading from file */

    while (get_line(fl, line))
    {
      tag_argument(line, tag);

      if (!strcmp(tag,"Dfpk"))
      {
        int index;struct epic_destiny_feat_pick pick;
        if (!epic_destiny_feat_read_pick(line,&index,&pick) || destiny_picks_seen[index]) {
          ch->player_specials->destiny_load_failed=true;
          fclose(fl); return -1;
        }
        destiny_picks_seen[index]=true;
        ch->player_specials->saved.destiny_feat_picks[index]=pick;
        continue;
      }
      if (!strcmp(tag,"Dfra"))
      {
        char *end;intmax_t ack;bool converted;
        errno=0;ack=strtoimax(line,&end,10);converted=end!=line;
        while (*end && isspace((unsigned char)*end)) ++end;
        if (destiny_ack_seen || errno || !converted || *end || ack<0 || ack>INT64_MAX) {
          ch->player_specials->destiny_load_failed=true;
          fclose(fl);return -1;
        }
        destiny_ack_seen=true;ch->player_specials->saved.destiny_respec_ack=(int64_t)ack;
        continue;
      }
      if (!strcmp(tag,"Dasq"))
      {
        char *end;intmax_t ack;bool converted;
        errno=0;ack=strtoimax(line,&end,10);converted=end!=line;
        while (*end && isspace((unsigned char)*end)) ++end;
        if (destiny_slot_ack_seen || errno || !converted || *end || ack<0 || ack>INT64_MAX) {
          ch->player_specials->destiny_load_failed=true;
          fclose(fl);return -1;
        }
        destiny_slot_ack_seen=true;ch->player_specials->saved.destiny_archmage_slot_ack=(int64_t)ack;
        continue;
      }
      if (!strcmp(tag,"Dasc"))
      {
        char *end;long value;errno=0;value=strtol(line,&end,10);
        while (*end && isspace((unsigned char)*end)) ++end;
        if (destiny_slot_class_seen || errno || end==line || *end || value<0 || value>NUM_CLASSES) {
          ch->player_specials->destiny_load_failed=true;fclose(fl);return -1;
        }
        destiny_slot_class_seen=true;ch->player_specials->saved.destiny_archmage_slot_class=(int)value;
        continue;
      }
      if (!strcmp(tag,"Dasm"))
      {
        char *end;long value;errno=0;value=strtol(line,&end,10);
        while (*end && isspace((unsigned char)*end)) ++end;
        if (destiny_slot_mask_seen || errno || end==line || *end || value<0 || value>7) {
          ch->player_specials->destiny_load_failed=true;fclose(fl);return -1;
        }
        destiny_slot_mask_seen=true;ch->player_specials->saved.destiny_archmage_slot_mask=(int)value;
        continue;
      }
      if (!strcmp(tag,"Dfsp"))
      {
        char *end; long spent; bool converted;
        errno=0; spent=strtol(line,&end,10); converted=end!=line;
        while (*end && isspace((unsigned char)*end)) ++end;
        if (destiny_feat_seen || errno || !converted || *end || spent<0 || spent>5) {
          ch->player_specials->destiny_load_failed=true;
          fclose(fl); return -1;
        }
        destiny_feat_seen=true;
        ch->player_specials->saved.destiny_feats_spent=(int)spent;
        continue;
      }
      if (!strcmp(tag, "Earn"))
      {
        ch->player_specials->destiny_load_failed = true;
        if (earnings_seen || !epic_destiny_earnings_read(fl,line,&DESTINY_EARN(ch)))
        {
          log("SYSERR: Invalid destiny earnings block in %s; original retained",filename);
          fclose(fl); return -1;
        }
        earnings_seen = true;
        continue;
      }
      if (!strcmp(tag,"Edat") || !strcmp(tag,"Eend"))
      {
        ch->player_specials->destiny_load_failed = true;
        log("SYSERR: Orphan destiny earnings field in %s; original retained",filename);
        fclose(fl); return -1;
      }
      if (!strcmp(tag, "Dest"))
      {
        ch->player_specials->destiny_load_failed = true;
        if (destiny_seen || !epic_destiny_read(fl, line, &EPIC_DESTINY(ch),
                                              destiny_error, sizeof(destiny_error)))
        {
          log("SYSERR: Invalid destiny record in %s: %s; original file retained", filename,
              destiny_seen ? "duplicate Dest block" : destiny_error);
          fclose(fl);
          return -1;
        }
        destiny_seen = true;
        continue;
      }
      if (!strcmp(tag,"Dcor") || !strcmp(tag,"Dmig") || !strcmp(tag,"Dday") ||
          !strcmp(tag,"Dpet") || !strcmp(tag,"Dlev") || !strcmp(tag,"Dbnd") || !strcmp(tag,"Dend"))
      {
        ch->player_specials->destiny_load_failed = true;
        log("SYSERR: Orphan destiny field in %s; original file retained", filename);
        fclose(fl);
        return -1;
      }

      switch (*tag)
      {
      case 'A':
        if (!strcmp(tag, "AmEM")) ch->player_specials->saved.ammo_enhancement_mote = atoi(line);
        if (!strcmp(tag, "AmJn")) GET_CRAFT(ch).ammo_job_remaining = MAX(0, MIN(10, atoi(line)));
        if (!strcmp(tag, "AmJM")) GET_CRAFT(ch).ammo_job_enhancement_mote = atoi(line);
        if (!strcmp(tag, "AmJb"))
          sscanf(line, "%d %d %d %d %d %d %d %d",
                 &GET_CRAFT(ch).ammo_job[0], &GET_CRAFT(ch).ammo_job[1],
                 &GET_CRAFT(ch).ammo_job[2], &GET_CRAFT(ch).ammo_job[3],
                 &GET_CRAFT(ch).ammo_job[4], &GET_CRAFT(ch).ammo_job[5],
                 &GET_CRAFT(ch).ammo_job[6], &GET_CRAFT(ch).ammo_job[7]);
        if (!strcmp(tag, "AmCf")) load_ammo_craft_settings(ch, line);
        if (!strcmp(tag, "AmPr")) GET_PREFERRED_AMMO(ch) = MAX(0, atoi(line));
        if (!strcmp(tag, "AiAu"))
        {
          long long ready;
          if (sscanf(line, "%lld", &ready) == 1 && ready >= 0)
            ch->player_specials->saved.irda_augment_ready = (time_t)ready;
        }
        if (!strcmp(tag, "AiMf"))
        {
          long long first, second, third;
          if (sscanf(line, "%lld %lld %lld", &first, &second, &third) == 3 &&
              first >= 0 && second >= 0 && third >= 0)
          {
            ch->player_specials->saved.irda_mirage_ready[0] = (time_t)first;
            ch->player_specials->saved.irda_mirage_ready[1] = (time_t)second;
            ch->player_specials->saved.irda_mirage_ready[2] = (time_t)third;
          }
        }
        if (!strcmp(tag, "AuDm") || !strcmp(tag, "AuBr"))
        {
          long long ready;
          if (sscanf(line, "%lld", &ready) == 1 && ready >= 0)
          {
            if (!strcmp(tag, "AuDm")) ch->player_specials->saved.aurak_dominate_ready = (time_t)ready;
            else ch->player_specials->saved.aurak_breath_ready = (time_t)ready;
          }
        }
        if (!strcmp(tag, "AuMp"))
        {
          int spent;
          long long refresh;
          if (sscanf(line, "%d %lld", &spent, &refresh) == 2 &&
              spent >= 0 && spent <= 10 && refresh >= 0)
          {
            ch->player_specials->saved.aurak_magic_spent = spent;
            ch->player_specials->saved.aurak_magic_refresh = (time_t)refresh;
          }
        }
        if (!strcmp(tag, "AiFm"))
          load_irda_form(ch, line);
        if (!strcmp(tag, "AlRc"))
        {
          int race;
          if (sscanf(line, "%d", &race) == 1 && race >= 0 && race < NUM_EXTENDED_RACES && race_list[race].is_pc)
          {
            ALTER_SELF_RACE(ch) = race;
            ch->player_specials->saved.alter_self_active = TRUE;
          }
        }
        else if (!strcmp(tag, "Ablt"))
          load_abilities(fl, ch);
        if (!strcmp(tag, "AbXP"))
          load_ability_exp(fl, ch);
        else if (!strcmp(tag, "Ac  "))
          GET_REAL_AC(ch) = atoi(line);
        else if (!strcmp(tag, "Acct"))
        {
          GET_ACCOUNT_NAME(ch) = strdup(line);
          if (ch->desc && ch->desc->account == NULL)
          {
            CREATE(ch->desc->account, struct account_data, 1);
            for (i = 0; i < MAX_CHARS_PER_ACCOUNT; i++)
              ch->desc->account->character_names[i] = NULL;

            load_account(GET_ACCOUNT_NAME(ch), ch->desc->account);
          }
        }
        else if (!strcmp(tag, "Act "))
        {
          if (sscanf(line, "%s %s %s %s", f1, f2, f3, f4) == 4)
          {
            PLR_FLAGS(ch)
            [0] = asciiflag_conv(f1);
            PLR_FLAGS(ch)
            [1] = asciiflag_conv(f2);
            PLR_FLAGS(ch)
            [2] = asciiflag_conv(f3);
            PLR_FLAGS(ch)
            [3] = asciiflag_conv(f4);
          }
          else
            PLR_FLAGS(ch)
          [0] = asciiflag_conv(line);
        }
        else if (!strcmp(tag, "Aff "))
        {
          if (sscanf(line, "%s %s %s %s", f1, f2, f3, f4) == 4)
          {
            AFF_FLAGS(ch)
            [0] = asciiflag_conv(f1);
            AFF_FLAGS(ch)
            [1] = asciiflag_conv(f2);
            AFF_FLAGS(ch)
            [2] = asciiflag_conv(f3);
            AFF_FLAGS(ch)
            [3] = asciiflag_conv(f4);
          }
          else
            AFF_FLAGS(ch)
          [0] = asciiflag_conv(line);
        }
        else if (!strcmp(tag, "AExp"))
          GET_ARTISAN_EXP(ch) = atoi(line);
        else if (!strcmp(tag, "Affs"))
          load_affects(fl, ch);
        else if (!strcmp(tag, "Alin"))
          GET_ALIGNMENT(ch) = atoi(line);
        else if (!strcmp(tag, "Age "))
          GET_CH_AGE(ch) = atoi(line);
        else if (!strcmp(tag, "AgeS"))
          (ch)->player_specials->saved.character_age_saved = atoi(line);
        else if (!strcmp(tag, "Alis"))
          read_aliases_ascii(fl, ch, atoi(line));
        else if (!strcmp(tag, "AMrk"))
        {
          if (GET_ARCANE_MARK(ch))
            free(GET_ARCANE_MARK(ch));
          GET_ARCANE_MARK(ch) = strdup(line);
        }
        break;

      case 'B':
        if (!strcmp(tag, "BStl"))
        {
          int passed;
          long long guard_vnum, expires;
          if (sscanf(line, "%lld %lld %d", &guard_vnum, &expires, &passed) == 3 &&
              guard_vnum >= 0 && guard_vnum <= IDXTYPE_MAX &&
              (mob_vnum)guard_vnum != NOBODY && (passed == 0 || passed == 1))
            remember_blocker_stealth_check(ch, (mob_vnum)guard_vnum, (time_t)expires, passed);
        }
        else if (!strcmp(tag, "Badp"))
          GET_BAD_PWS(ch) = atoi(line);
        else if (!strcmp(tag, "BGnd"))
          GET_BACKGROUND(ch) = atoi(line);
        else if (!strcmp(tag, "Bond"))
          ch->player.bonds = fread_string(fl, buf2);
        else if (!strcmp(tag, "Bag1"))
          GET_BAG_NAME(ch, 1) = strdup(line);
        else if (!strcmp(tag, "Blst"))
          BLASTING(ch) = atoi(line);
        else if (!strcmp(tag, "Bag2"))
          GET_BAG_NAME(ch, 2) = strdup(line);
        else if (!strcmp(tag, "Bag3"))
          GET_BAG_NAME(ch, 3) = strdup(line);
        else if (!strcmp(tag, "Bag4"))
          GET_BAG_NAME(ch, 4) = strdup(line);
        else if (!strcmp(tag, "Bag5"))
          GET_BAG_NAME(ch, 5) = strdup(line);
        else if (!strcmp(tag, "Bag6"))
          GET_BAG_NAME(ch, 6) = strdup(line);
        else if (!strcmp(tag, "Bag7"))
          GET_BAG_NAME(ch, 7) = strdup(line);
        else if (!strcmp(tag, "Bag8"))
          GET_BAG_NAME(ch, 8) = strdup(line);
        else if (!strcmp(tag, "Bag9"))
          GET_BAG_NAME(ch, 9) = strdup(line);
        else if (!strcmp(tag, "Bag0"))
          GET_BAG_NAME(ch, 10) = strdup(line);
        else if (!strcmp(tag, "Bane"))
          GET_BANE_TARGET_TYPE(ch) = atoi(line);
        else if (!strcmp(tag, "BGrd"))
          ch->player.background = fread_string(fl, buf2);
        else if (!strcmp(tag, "Bomb"))
          load_bombs(fl, ch);
        else if (!strcmp(tag, "Bost"))
          GET_BOOSTS(ch) = atoi(line);
        else if (!strcmp(tag, "Bmgv"))
        {
          int version;
          if (sscanf(line, "%d", &version) != 1 || version != 1) { fclose(fl); return -1; }
          ch->player_specials->saved.legacy_undead_boost_version = version;
        }
        else if (!strcmp(tag, "Bank"))
          GET_BANK_GOLD(ch) = atoi(line);
        else if (!strcmp(tag, "Brth"))
          ch->player.time.birth = atol(line);
        else if (!strcmp(tag, "Buff"))
          load_buffs(fl, ch);
        else if (!strcmp(tag, "BfLs"))
          load_buff_lists(fl, ch);
        else if (!strcmp(tag, "BoS1"))
          GET_WARLOCK_BOOK_SPELL(ch, 0) = atoi(line);
        else if (!strcmp(tag, "BoS2"))
          GET_WARLOCK_BOOK_SPELL(ch, 1) = atoi(line);
        else if (!strcmp(tag, "BoC1"))
          GET_WARLOCK_BOOK_COOLDOWN(ch, 0) = atoi(line);
        else if (!strcmp(tag, "BoC2"))
          GET_WARLOCK_BOOK_COOLDOWN(ch, 1) = atoi(line);
        break;

      case 'C':
        if (!strcmp(tag, "CaTr"))
          load_called_training(ch, line);
        if (!strcmp(tag, "CiCd"))
        {
          int index; long long value;
          if (sscanf(line, "%d %lld", &index, &value) == 2 && index >= 0 && index < CI_COOLDOWNS)
            CI_READY(ch, index) = value > 0 ? (time_t)value : 0;
          break;
        }
        if (!strcmp(tag, "CbFt"))
        {
          sscanf(line, "%d %s %s %s %s", &i, f1, f2, f3, f4);
          if (i < 0 || i >= NUM_CFEATS)
          {
            log("load_char: %s combat feat record out of range: %s", GET_NAME(ch), line);
            break;
          }
          ch->char_specials.saved.combat_feats[i][0] = asciiflag_conv(f1);
          ch->char_specials.saved.combat_feats[i][1] = asciiflag_conv(f2);
          ch->char_specials.saved.combat_feats[i][2] = asciiflag_conv(f3);
          ch->char_specials.saved.combat_feats[i][3] = asciiflag_conv(f4);
        }
        else if (!strcmp(tag, "CSp1"))
          GET_CRAFT(ch).craft_specialization[0] = atoi(line);
        else if (!strcmp(tag, "CSp2"))
          GET_CRAFT(ch).craft_specialization[1] = atoi(line);
        else if (!strcmp(tag, "Cfpt"))
          load_class_feat_points(fl, ch);
        else if (!strcmp(tag, "Cha "))
          GET_REAL_CHA(ch) = atoi(line);
        else if (!strcmp(tag, "Clas"))
          GET_CLASS(ch) = atoi(line);
        else if (!strcmp(tag, "ClkT"))
          GET_SETCLOAK_TIMER(ch) = atoi(line);
        else if (!strcmp(tag, "Coll"))
          load_spell_collection(fl, ch);
        else if (!strcmp(tag, "Con "))
          GET_REAL_CON(ch) = atoi(line);
        else if (!strcmp(tag, "CfMt"))
          load_craft_mats_onhand(fl, ch);
        else if (!strcmp(tag, "CLoc"))
          load_coord_location(fl, ch);
        else if (!strcmp(tag, "CLvl"))
          load_class_level(fl, ch);
        else if (!strcmp(tag, "Cln "))
          GET_CLAN(ch) = atoi(line);
        else if (!strcmp(tag, "CNot"))
          clan_restore_login_notice(ch, line);
        else if (!strcmp(tag, "CApp"))
        {
          int result;
          char name[61];
          if (sscanf(line, "%d %60[^\r\n]", &result, name) == 2 && (result == 1 || result == 2))
          {
            ch->player_specials->saved.clan_application_result = result;
            strlcpy(ch->player_specials->saved.clan_application_name, name,
                    sizeof(ch->player_specials->saved.clan_application_name));
          }
        }
        else if (!strcmp(tag, "Clrk"))
          GET_CLANRANK(ch) = atoi(line);
        else if (!strcmp(tag, "Clty"))
          load_cruelties(fl, ch);
        else if (!strcmp(tag, "CPts"))
          GET_CLANPOINTS(ch) = atoi(line);
        else if (!strcmp(tag, "Cvnm"))
          GET_AUTOCQUEST_VNUM(ch) = atoi(line);
        else if (!strcmp(tag, "Cmnm"))
          GET_AUTOCQUEST_MAKENUM(ch) = atoi(line);
        else if (!strcmp(tag, "Cqps"))
          GET_AUTOCQUEST_QP(ch) = atoi(line);
        else if (!strcmp(tag, "Cexp"))
          GET_AUTOCQUEST_EXP(ch) = atoi(line);
        else if (!strcmp(tag, "Cgld"))
          GET_AUTOCQUEST_GOLD(ch) = atoi(line);
        else if (!strcmp(tag, "Cdsc"))
          GET_AUTOCQUEST_DESC(ch) = strdup(line);
        else if (!strcmp(tag, "Cmat"))
          GET_AUTOCQUEST_MATERIAL(ch) = atoi(line);
        else if (!strcmp(tag, "ChEn"))
          ch->player_specials->saved.channel_energy_type = atoi(line);
        else if (!strcmp(tag, "CrAf"))
          load_craft_affects(fl, ch);
        else if (!strcmp(tag, "CrMo"))
          load_craft_motes(fl, ch);
        else if (!strcmp(tag, "CrMa"))
          load_craft_materials(fl, ch);
        else if (!strcmp(tag, "CrMe"))
          GET_CRAFT(ch).crafting_method = atoi(line);
        else if (!strcmp(tag, "CrIT"))
          GET_CRAFT(ch).crafting_item_type = atoi(line);
        else if (!strcmp(tag, "CrSp"))
          GET_CRAFT(ch).crafting_specific = atoi(line);
        else if (!strcmp(tag, "CrSk"))
          GET_CRAFT(ch).skill_type = atoi(line);
        else if (!strcmp(tag, "CrRe"))
          GET_CRAFT(ch).crafting_recipe = atoi(line);
        else if (!strcmp(tag, "CrVt"))
          GET_CRAFT(ch).craft_variant = atoi(line);
        else if (!strcmp(tag, "CrMe"))
          GET_CRAFT(ch).crafting_method = atoi(line);
        else if (!strcmp(tag, "CrEn"))
          GET_CRAFT(ch).enhancement = atoi(line);
        else if (!strcmp(tag, "CrEM"))
          GET_CRAFT(ch).enhancement_motes_required = atoi(line);
        else if (!strcmp(tag, "CrRl"))
          GET_CRAFT(ch).skill_roll = atoi(line);
        else if (!strcmp(tag, "CrDC"))
          GET_CRAFT(ch).dc = atoi(line);
        else if (!strcmp(tag, "CrDu"))
          GET_CRAFT(ch).craft_duration = atoi(line);
        else if (!strcmp(tag, "CrKy"))
        {
          if (GET_CRAFT(ch).keywords)
            free(GET_CRAFT(ch).keywords);
          GET_CRAFT(ch).keywords = strdup(line);
        }
        else if (!strcmp(tag, "CrSD"))
        {
          if (GET_CRAFT(ch).short_description)
            free(GET_CRAFT(ch).short_description);
          GET_CRAFT(ch).short_description = strdup(line);
        }
        else if (!strcmp(tag, "CrRD"))
        {
          if (GET_CRAFT(ch).room_description)
            free(GET_CRAFT(ch).room_description);
          GET_CRAFT(ch).room_description = strdup(line);
        }
        else if (!strcmp(tag, "CrEx"))
        {
          if (GET_CRAFT(ch).ex_description)
            free(GET_CRAFT(ch).ex_description);
          GET_CRAFT(ch).ex_description = strdup(line);
        }
        else if (!strcmp(tag, "CrOL"))
          GET_CRAFT(ch).obj_level = atoi(line);
        else if (!strcmp(tag, "CrLA"))
          GET_CRAFT(ch).level_adjust = atoi(line);
        else if (!strcmp(tag, "CrCa"))
          GET_CRAFT(ch).catalysts_used = MAX(0, MIN(atoi(line), CRAFT_CATALYST_MAX));
        else if (!strcmp(tag,"ClGQ")) strlcpy(ch->player_specials->clan_objective_pending[0],strlen(line)<256?line:"invalid-event",256);
        else if (!strcmp(tag,"ClBQ")) strlcpy(ch->player_specials->clan_objective_pending[1],strlen(line)<256?line:"invalid-event",256);
        else if (!strcmp(tag,"ClQM")) {
          char uid[33]; int paid;
          if (sscanf(line,"%32s %d",uid,&paid)==2 && legendary_uuid_valid(uid) && (paid==0||paid==1)) {
            strlcpy(ch->player_specials->clan_qm_lock,uid,33);ch->player_specials->clan_qm_paid=paid;
          } else strlcpy(ch->player_specials->clan_qm_lock,"invalid-operation",33);
        }
        else if (!strcmp(tag,"ClDv")) {
          char uid[33];int stage;
          if(sscanf(line,"%32s %d",uid,&stage)==2 && legendary_uuid_valid(uid) && stage>=0 && stage<=3) {
            strlcpy(ch->player_specials->clan_delivery_lock,uid,33);ch->player_specials->clan_delivery_stage=stage;
          } else strlcpy(ch->player_specials->clan_delivery_lock,"invalid-operation",33);
        }
        else if (!strcmp(tag, "ClSE")) {
          if (strlen(line)==32) strlcpy(GET_CRAFT(ch).clan_supply_event,line,33);
        }
        else if (!strcmp(tag, "ClSU")) {
          if (strlen(line)==32) strlcpy(GET_CRAFT(ch).clan_supply_uid,line,33);
        }
        else if (!strcmp(tag, "ClSA")) GET_CRAFT(ch).clan_supply_account = atoll(line);
        else if (!strcmp(tag, "ClST")) GET_CRAFT(ch).clan_supply_at = atoll(line);
        else if (!strcmp(tag, "CrSN"))
          GET_CRAFT(ch).supply_num_required = atoi(line);
        else if (!strcmp(tag, "CrSR"))
          GET_SURVEY_ROOMS(ch) = atoi(line);
        else if (!strcmp(tag, "SECd"))
          GET_SURVEY_EXP_COOLDOWN(ch) = (time_t)atoi(line);
        else if (!strcmp(tag, "CrIy"))
          GET_CRAFT(ch).instrument_type = atoi(line);
        else if (!strcmp(tag, "CrIQ"))
          GET_CRAFT(ch).instrument_quality = atoi(line);
        else if (!strcmp(tag, "CrIE"))
          GET_CRAFT(ch).instrument_effectiveness = atoi(line);
        else if (!strcmp(tag, "CrIB"))
          GET_CRAFT(ch).instrument_breakability = atoi(line);
        else if (!strcmp(tag, "CrI1"))
          GET_CRAFT(ch).instrument_motes[1] = atoi(line);
        else if (!strcmp(tag, "CrI2"))
          GET_CRAFT(ch).instrument_motes[2] = atoi(line);
        else if (!strcmp(tag, "CrI3"))
          GET_CRAFT(ch).instrument_motes[3] = atoi(line);
        else if (!strcmp(tag, "CrAS"))
          GET_CRAFT(ch).supply_active_slot = atoi(line);

        break;

      case 'D':
        if (!strcmp(tag, "DmgR"))
          load_dr(fl, ch);
        else if (!strcmp(tag, "Desc"))
          ch->player.description = fread_string(fl, buf2);
        else if (!strcmp(tag, "DgGn"))
        {
          unsigned long long generation = 0;
          if (sscanf(line, "%llu", &generation) == 1 &&
              generation > ch->player_specials->saved.disguise_generation)
            ch->player_specials->saved.disguise_generation = generation;
        }
        else if (!strcmp(tag, "DgA2"))
          load_cosmetic_disguise(ch, line);
        else if (!strcmp(tag, "DgAp"))
        {
          /* Previous free-text disguises must be reapplied with shared descriptor IDs. */
          unsigned long long old_instance = 0;
          if (sscanf(line, "%llu", &old_instance) == 1 &&
              old_instance > ch->player_specials->saved.disguise_generation)
            ch->player_specials->saved.disguise_generation = old_instance;
        }
        else if (!strcmp(tag, "DgOb"))
          load_disguise_observation(ch, line);
        else if (!strcmp(tag, "DvCD"))
          ch->player_specials->saved.device_creation_cooldown = (time_t)atol(line);
        else if (!strcmp(tag, "Dvis"))
          load_devices(fl, ch);
        else if (!strcmp(tag, "DrgB"))
          GET_DRAGONBORN_ANCESTRY(ch) = atoi(line);
        else if (!strcmp(tag, "DAd1"))
          GET_PC_ADJECTIVE_1(ch) = atoi(line);
        else if (!strcmp(tag, "DAd2"))
          GET_PC_ADJECTIVE_2(ch) = atoi(line);
        else if (!strcmp(tag, "DDs1"))
          GET_PC_DESCRIPTOR_1(ch) = atoi(line);
        else if (!strcmp(tag, "DDs2"))
          GET_PC_DESCRIPTOR_2(ch) = atoi(line);
        else if (!strcmp(tag, "Dex "))
          GET_REAL_DEX(ch) = atoi(line);
        else if (!strcmp(tag, "DRMd"))
          GET_DR_MOD(ch) = atoi(line);
        else if (!strcmp(tag, "Drnk"))
          GET_COND(ch, DRUNK) = atoi(line);
        else if (!strcmp(tag, "Drol"))
          GET_REAL_DAMROLL(ch) = atoi(line);
        else if (!strcmp(tag, "Disc"))
          load_discoveries(fl, ch);
        else if (!strcmp(tag, "DipT"))
          GET_DIPTIMER(ch) = atoi(line);
        else if (!strcmp(tag, "DRac"))
          GET_DISGUISE_RACE(ch) = atoi(line);
        else if (!strcmp(tag, "DDex"))
          GET_DISGUISE_DEX(ch) = atoi(line);
        else if (!strcmp(tag, "DStr"))
          GET_DISGUISE_STR(ch) = atoi(line);
        else if (!strcmp(tag, "DCon"))
          GET_DISGUISE_CON(ch) = atoi(line);
        else if (!strcmp(tag, "DAC "))
          GET_DISGUISE_AC(ch) = atoi(line);
        else if (!strcmp(tag, "Dom1"))
          GET_1ST_DOMAIN(ch) = atoi(line);
        else if (!strcmp(tag, "Dom2"))
          GET_2ND_DOMAIN(ch) = atoi(line);
        else if (!strcmp(tag, "DrMU"))
          DRAGON_MAGIC_USES(ch) = atoi(line);
        else if (!strcmp(tag, "DrMT"))
          DRAGON_MAGIC_TIMER(ch) = atoi(line);
        else if (!strcmp(tag, "DrBT"))
          GET_DRAGON_BOND_TYPE(ch) = atoi(line);
        else if (!strcmp(tag, "DrDT"))
          GET_DRAGON_RIDER_DRAGON_TYPE(ch) = atoi(line);
        break;

      case 'E':
        if (!strcmp(tag, "EiTr"))
          load_eidolon_training(ch, line);
        if(!strcmp(tag,"E3Cd") || !strcmp(tag,"E3St"))
        {
          int index;long long value;
          if(sscanf(line,"%d %lld",&index,&value)==2 && index>=0)
          {
            if(!strcmp(tag,"E3Cd") && index<11) EPIC_THIRD(ch).ready[index]=MAX(0,value);
            if(!strcmp(tag,"E3St") && index<20) EPIC_THIRD(ch).value[index]=(index==E3_OP_END ? 0 : value);
          }
          break;
        }
        if (!strcmp(tag, "E2Cd"))
        { int index; long long ready; if(sscanf(line,"%d %lld",&index,&ready)==2 && index>=0 && index<14) EPIC_SECOND(ch).ready[index]=MAX(0,ready); break; }
        if (!strcmp(tag, "E2St"))
        {
          long long v[10]={0}; int hp=0,slot=0,dc=0,pulses=0,cl=0;
          if(sscanf(line,"%lld %lld %lld %lld %lld %lld %lld %lld %lld %d %d %d %d %d",&v[0],&v[1],&v[2],&v[3],&v[4],&v[5],&v[6],&v[7],&v[8],&hp,&slot,&dc,&pulses,&cl)==14)
          {
            struct epic_second_state *e=&EPIC_SECOND(ch);
            e->rebuttal=v[0];e->aegis_expiry=v[1];e->infusion_expiry=v[2];e->infusion_proc=v[3];e->command_expiry=v[4];e->smite_expiry=v[5];e->bomb_expiry=v[6];e->bulwark_next=v[7];e->bulwark_end=v[8];
            e->aegis_hp=LIMIT(hp,0,30);e->bomb_slot=LIMIT(slot,0,MAX_BOMBS_ALLOWED);e->bulwark_dc=dc;e->bulwark_pulses=LIMIT(pulses,0,2);e->smite_class=cl;
          }
          break;
        }
        if (!strcmp(tag,"E2Wp")) { if(legendary_uuid_valid(line)) strlcpy(EPIC_SECOND(ch).weapon_id,line,33); break; }
        if (!strcmp(tag,"E2Gm")) { if(legendary_uuid_valid(line)) strlcpy(EPIC_SECOND(ch).golem_uuid,line,33); break; }
        if (!strcmp(tag,"E2Cm")) { if(legendary_uuid_valid(line)) strlcpy(EPIC_SECOND(ch).command_uuid,line,33); break; }
        if (!strcmp(tag, "EpCh"))
        {
          struct epic_feat_choices *e = &EPIC_CHOICES(ch);
          sscanf(line, "%d %d %d %d %d %d %d %d %d %d %d %d", &e->craft_category, &e->capacity_class,
                 &e->powers[0], &e->powers[1], &e->powers[2], &e->powers[3], &e->powers[4], &e->powers[5], &e->summon_doctrine, &e->companion_element, &e->anatomy_weapon, &e->discipline);
          if(e->discipline<0 || e->discipline>6)e->discipline=0;
          if(e->anatomy_weapon<0 || e->anatomy_weapon>NUM_WEAPON_TYPES)e->anatomy_weapon=0;
          if(e->summon_doctrine<0 || e->summon_doctrine>2) e->summon_doctrine=0;
          if(e->companion_element<0 || e->companion_element>4) e->companion_element=0;
          if (e->craft_category < 0 || e->craft_category > 2) e->craft_category=0;
          if (e->capacity_class < 0 || e->capacity_class > NUM_CLASSES) e->capacity_class=0;
          for (i=0;i<6;i++)
            if (e->powers[i]<PSIONIC_POWER_START || e->powers[i]>=PSIONIC_IMPALE_MIND) e->powers[i]=0;
          break;
        }
        if (!strcmp(tag, "EpTm"))
        {
          long v[9] = {0};
          sscanf(line, "%ld %ld %ld %ld %ld %ld %ld %ld %ld", &v[0], &v[1], &v[2], &v[3],
                 &v[4], &v[5], &v[6], &v[7], &v[8]);
          for (i=0;i<4;i++) EPIC_TIMERS(ch).ready[i]=MAX(0,v[i]);
          for (i=0;i<3;i++) EPIC_TIMERS(ch).armed[i]=MAX(0,v[i+4]);
          EPIC_TIMERS(ch).ward_expiry=MAX(0,v[7]); EPIC_TIMERS(ch).ward_type=v[8];
          break;
        }
        if (!strcmp(tag, "ECrd")) { ch->player_specials->estate_credit_receipt = strtoull(line, NULL, 10); break; }
        if (!strcmp(tag, "EDbt")) { ch->player_specials->estate_debit_receipt = strtoull(line, NULL, 10); break; }
        if (!strcmp(tag, "Exp "))
          GET_EXP(ch) = atoi(line);
        else if (!strcmp(tag, "Evnt"))
          load_events(fl, ch);
        else if (!strcmp(tag, "Evol"))
          load_evolutions(fl, ch);
        else if (!strcmp(tag, "Ecfp"))
          load_epic_class_feat_points(fl, ch);
        else if (!strcmp(tag, "Efpt"))
          GET_EPIC_FEAT_POINTS(ch) = atoi(line);
        else if (!strcmp(tag, "EpCs"))
          GET_EPIC_SPELL_CASTS(ch) = atoi(line);
        else if (!strcmp(tag, "EpRg"))
          GET_EPIC_SPELL_REGEN_TIMER(ch) = atoi(line);
        else if (!strcmp(tag, "EpPc"))
          GET_EPIC_PREPARATION_CASTS(ch) = atoi(line);
        else if (!strcmp(tag, "EpPr"))
          GET_EPIC_PREPARATION_REGEN_TIMER(ch) = atoi(line);
        else if (!strcmp(tag, "EidB"))
          GET_EIDOLON_BASE_FORM(ch) = atoi(line);
        else if (!strcmp(tag, "EidC"))
          CALL_EIDOLON_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "EfMU"))
          EFREETI_MAGIC_USES(ch) = atoi(line);
        else if (!strcmp(tag, "EfMT"))
          EFREETI_MAGIC_TIMER(ch) = atoi(line);
        else if (!strcmp(tag, "EldE"))
          GET_ELDRITCH_ESSENCE(ch) = atoi(line);
        else if (!strcmp(tag, "EldS"))
          GET_ELDRITCH_SHAPE(ch) = atoi(line);
        else if (!strcmp(tag, "EncM"))
          GET_ENCUMBRANCE_MOD(ch) = atoi(line);
        break;

      case 'F':
        if (!strcmp(tag, "Frez"))
          GET_FREEZE_LEV(ch) = atoi(line);
        if (!strcmp(tag, "FBAB"))
          FIXED_BAB(ch) = atoi(line);
        else if (!strcmp(tag, "FaEn"))
          load_favored_enemy(fl, ch);
        else if (!strcmp(tag, "FaTr"))
          load_favored_terrains(fl, ch);
        else if (!strcmp(tag, "FaAd"))
          GET_FACTION_STANDING(ch, FACTION_ADVENTURERS) = atol(line);
        else if (!strcmp(tag, "Feat"))
          load_feats(fl, ch);
        else if (!strcmp(tag, "FrgC"))
          GET_FORAGE_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "FLGT"))
          FLEETING_GLANCE_TIMER(ch) = MIN(atoi(line), BLOODLINE_WINDOW_SECONDS / BLOODLINE_ROUND_SECONDS);
        else if (!strcmp(tag, "Flaw"))
          ch->player.flaws = fread_string(fl, buf2);
        else if (!strcmp(tag, "FdBn"))
          ch->player_specials->saved.active_fiendish_boons = atoi(line);
        else if (!strcmp(tag, "FLGU"))
          FLEETING_GLANCE_USES(ch) = atoi(line);
        else if (!strcmp(tag, "Ftpt"))
          GET_FEAT_POINTS(ch) = atoi(line);
        else if (!strcmp(tag, "FSWT"))
          FEY_SHADOW_WALK_TIMER(ch) = MIN(atoi(line), BLOODLINE_WINDOW_SECONDS / BLOODLINE_ROUND_SECONDS);
        else if (!strcmp(tag, "FSWU"))
          FEY_SHADOW_WALK_USES(ch) = atoi(line);
        else if (!strcmp(tag, "FstH"))
          GET_FAST_HEALING_MOD(ch) = atoi(line);
        else if (!strcmp(tag, "FttD"))
          GET_FIGHT_TO_THE_DEATH_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "FDQs"))
          load_failed_dialogue_quests(fl, ch);
        break;

      case 'G':
        if (!strcmp(tag, "Gold"))
          GET_GOLD(ch) = atoi(line);
        if (!strcmp(tag, "GolT"))
          ch->char_specials.saved.golem_stored_type = atoi(line);
        else if (!strcmp(tag, "GolA"))
          ch->char_specials.saved.golem_appearance = atoi(line);
        else if (!strcmp(tag, "GolS"))
          ch->char_specials.saved.golem_stored_size = atoi(line);
        else if (!strcmp(tag, "GolH"))
          ch->char_specials.saved.golem_stored_hp = atoi(line);
        else if (!strcmp(tag, "GolC"))
          ch->char_specials.saved.golem_recall_cooldown = atol(line);
        else if (!strcmp(tag, "GolD"))
          ch->char_specials.saved.golem_directive = atoi(line);
        else if (!strcmp(tag, "God "))
          GET_DEITY(ch) = atoi(line);
        else if (!strcmp(tag, "GMCP") && ch->desc)
          ch->desc->pProtocol->bGMCP = atoi(line);
        else if (!strcmp(tag, "GrDs"))
          GET_GRAND_DISCOVERY(ch) = atoi(line);
        else if (!strcmp(tag, "GjTp"))
          ch->player_specials->inq_greater_judgment_type = atoi(line);
        else if (!strcmp(tag, "GTCT"))
          GRAVE_TOUCH_TIMER(ch) = MIN(atoi(line), BLOODLINE_WINDOW_SECONDS / BLOODLINE_ROUND_SECONDS);
        else if (!strcmp(tag, "GTCU"))
          GRAVE_TOUCH_USES(ch) = atoi(line);
        else if (!strcmp(tag, "GODT"))
          GRASP_OF_THE_DEAD_TIMER(ch) = MIN(atoi(line), BLOODLINE_WINDOW_SECONDS / BLOODLINE_ROUND_SECONDS);
        else if (!strcmp(tag, "GODU"))
          GRASP_OF_THE_DEAD_USES(ch) = atoi(line);
        else if (!strcmp(tag, "Goal"))
          ch->player.goals = fread_string(fl, buf2);
        break;

      case 'H':
        if (!strcmp(tag, "HpMd"))
        {
          int mode = atoi(line);
          GET_HOOPAK_MODE(ch) = mode >= HOOPAK_MODE_HYBRID && mode <= HOOPAK_MODE_MELEE ? mode : HOOPAK_MODE_HYBRID;
          break;
        }
        if (!strcmp(tag, "Hous")) { ch->player_specials->housing_house_id = atol(line); break; }
        if (!strcmp(tag, "Hrom")) { ch->player_specials->housing_room_id = atol(line); break; }
        if (!strcmp(tag, "Hit "))
          load_HMVS(ch, line, LOAD_HIT);
        else if (!strcmp(tag, "Hite"))
          GET_HEIGHT(ch) = atoi(line);
        else if (!strcmp(tag, "HECn"))
          HIGH_ELF_CANTRIP(ch) = atoi(line);
        else if (!strcmp(tag, "HlyW"))
          GET_HOLY_WEAPON_TYPE(ch) = atoi(line);
        else if (!strcmp(tag, "Home"))
          GET_REGION(ch) = atoi(line);
        else if (!strcmp(tag, "HomT"))
          GET_HOMETOWN(ch) = atoi(line);
        else if (!strcmp(tag, "Host"))
        {
          if (GET_HOST(ch))
            free(GET_HOST(ch));
          GET_HOST(ch) = strdup(line);
        }
        else if (!strcmp(tag, "HPRg"))
          GET_HP_REGEN(ch) = atoi(line);
        else if (!strcmp(tag, "Hrol"))
          GET_REAL_HITROLL(ch) = atoi(line);
        else if (!strcmp(tag, "Hung"))
          GET_COND(ch, HUNGER) = atoi(line);
        break;

      case 'I':
        if (!strcmp(tag, "Id  "))
          GET_IDNUM(ch) = atol(line);
        else if (!strcmp(tag, "InqT"))
          GET_FAVORED_TERRAIN(ch) = atoi(line);
        else if (!strcmp(tag, "InqR"))
          GET_FAVORED_TERRAIN_RESET(ch) = atol(line);
        else if (!strcmp(tag, "Idel"))
          ch->player.ideals = fread_string(fl, buf2);
        else if (!strcmp(tag, "InMa"))
          load_innate_magic_queue(fl, ch);
        else if (!strcmp(tag, "Intr"))
          load_introductions(fl, ch);
        else if (!strcmp(tag, "Int "))
          GET_REAL_INT(ch) = atoi(line);
        else if (!strcmp(tag, "Invs"))
          GET_INVIS_LEV(ch) = atoi(line);
        else if (!strcmp(tag, "InFT"))
          INCORPOREAL_FORM_TIMER(ch) = MIN(atoi(line), BLOODLINE_WINDOW_SECONDS / BLOODLINE_ROUND_SECONDS);
        else if (!strcmp(tag, "InFU"))
          INCORPOREAL_FORM_USES(ch) = atoi(line);
        else if (!strcmp(tag, "ITtl"))
          GET_IMM_TITLE(ch) = strdup(line);
        break;

      case 'J':
        if (!strcmp(tag, "Judg"))
          load_judgements(fl, ch);
        break;

      case 'K':
        if (!strcmp(tag, "KnSp"))
          load_known_spells(fl, ch);
        else if (!strcmp(tag, "KpkS"))
          GET_KAPAK_SALIVA_HEALING_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "KEvo"))
          load_known_evolutions(fl, ch);
        break;

      case 'L':
        if (!strcmp(tag, "LgTx")) {
          if (legendary_uuid_valid(line)) memcpy(ch->player_specials->legendary_operation, line, 33);
          else snprintf(ch->player_specials->legendary_operation, 33, "invalid-operation");
          break;
        }
        if (!strcmp(tag, "Last"))
          ch->player.time.logon = atol(line);
        else if (!strcmp(tag, "Lang"))
          load_languages(fl, ch);
        else if (!strcmp(tag, "Lern"))
          GET_PRACTICES(ch) = atoi(line);
        else if (!strcmp(tag, "Levl"))
          GET_LEVEL(ch) = atoi(line);
        else if (!strcmp(tag, "Lmot"))
          GET_LAST_MOTD(ch) = atoi(line);
        else if (!strcmp(tag, "LrEn"))
          load_loremaster_int_array(fl, ch->player_specials->saved.loremaster_entry_classes,
                                    NUM_CLASSES);
        else if (!strcmp(tag, "LrAd"))
          load_loremaster_int_array(fl, ch->player_specials->saved.loremaster_caster_class,
                                    MAX_LOREMASTER_LEVELS);
        else if (!strcmp(tag, "LrSc"))
          load_loremaster_int_array(fl, ch->player_specials->saved.loremaster_secrets,
                                    NUM_LOREMASTER_SECRETS);
        else if (!strcmp(tag, "LrIM"))
          GET_LOREMASTER_INSTANT_MASTERY_SKILL(ch) = atoi(line);
        else if (!strcmp(tag, "LrAK"))
          GET_LOREMASTER_APPLICABLE_KNOWLEDGE_FEAT(ch) = atoi(line);
        else if (!strcmp(tag, "LrNf"))
          GET_LOREMASTER_NEWFOUND_CLASS(ch) = atoi(line);
        else if (!strcmp(tag, "LrMn"))
          GET_LOREMASTER_MORE_NEWFOUND_CLASS(ch) = atoi(line);
        else if (!strcmp(tag, "Lnew"))
          GET_LAST_NEWS(ch) = atoi(line);
        else if (!strcmp(tag, "LTCT"))
          LAUGHING_TOUCH_TIMER(ch) = MIN(atoi(line), BLOODLINE_WINDOW_SECONDS / BLOODLINE_ROUND_SECONDS);
        else if (!strcmp(tag, "LTCU"))
          LAUGHING_TOUCH_USES(ch) = atoi(line);
        else if (!strcmp(tag, "LstR"))
          GET_LAST_ROOM(ch) = atoi(line);
        break;

      case 'M':
        if (!strcmp(tag, "Move"))
          load_HMVS(ch, line, LOAD_MOVE);
        else if (!strcmp(tag, "Mote"))
          load_craft_motes_onhand(fl, ch);
        else if (!strcmp(tag, "Mrph"))
          IS_MORPHED(ch) = atol(line);
        else if (!strcmp(tag, "MFrm"))
          MERGE_FORMS_TIMER(ch) = atoi(line);
        else if (!strcmp(tag, "Mrcy"))
          load_mercies(fl, ch);
        else if (!strcmp(tag, "Mat "))
        {
          /* Phase 4.5: Load individual wilderness material entries */
          int category, subtype, quality, quantity;
          if (sscanf(line, "%d %d %d %d", &category, &subtype, &quality, &quantity) == 4)
          {
            /* Ensure material storage is initialized */
            if (!ch->player_specials)
            {
              CREATE(ch->player_specials, struct player_special_data, 1);
            }
            /* Find the first empty slot to load this material */
            int i;
            for (i = 0; i < MAX_STORED_MATERIALS; i++)
            {
              if (ch->player_specials->saved.stored_materials[i].quantity == 0)
              {
                if (validate_material_data(category, subtype, quality) && quantity > 0)
                {
                  ch->player_specials->saved.stored_materials[i].category = category;
                  ch->player_specials->saved.stored_materials[i].subtype = subtype;
                  ch->player_specials->saved.stored_materials[i].quality = quality;
                  ch->player_specials->saved.stored_materials[i].quantity = quantity;
                }
                break;
              }
            }
          }
        }
        // Faction mission system
        else if (!strcmp(tag, "MiCu"))
          GET_CURRENT_MISSION(ch) = atoi(line);
        else if (!strcmp(tag, "MiCr"))
          GET_MISSION_CREDITS(ch) = atol(line);
        else if (!strcmp(tag, "MiCd"))
          GET_MISSION_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "MiSt"))
          GET_MISSION_STANDING(ch) = atoi(line);
        else if (!strcmp(tag, "MiFa"))
          GET_MISSION_FACTION(ch) = atoi(line);
        else if (!strcmp(tag, "MiRe"))
          GET_MISSION_REP(ch) = atoi(line);
        else if (!strcmp(tag, "MiXp"))
          GET_MISSION_EXP(ch) = atol(line);
        else if (!strcmp(tag, "MiDf"))
          GET_MISSION_DIFFICULTY(ch) = atoi(line);
        else if (!strcmp(tag, "MiRN"))
          GET_MISSION_NPC_NAME_NUM(ch) = atoi(line);
        else if (!strcmp(tag, "MiRm"))
          GET_CURRENT_MISSION_ROOM(ch) = atoi(line);
        else if (!strcmp(tag, "MVRg"))
          GET_MV_REGEN(ch) = atoi(line);
        /* Moon bonus spells */
        else if (!strcmp(tag, "MBSp"))
          ch->player_specials->saved.moon_bonus_spells = atoi(line);
        else if (!strcmp(tag, "MBSU"))
          ch->player_specials->saved.moon_bonus_spells_used = atoi(line);
        else if (!strcmp(tag, "MBSR"))
          ch->player_specials->saved.moon_bonus_regen_timer = atoi(line);
        break;

      case 'N':
        if (!strcmp(tag, "Name"))
          GET_PC_NAME(ch) = strdup(line);
        else if (!strcmp(tag, "NAr0"))
          NEW_ARCANA_SLOT(ch, 0) = atoi(line);
        else if (!strcmp(tag, "NAr1"))
          NEW_ARCANA_SLOT(ch, 1) = atoi(line);
        else if (!strcmp(tag, "NAr2"))
          NEW_ARCANA_SLOT(ch, 2) = atoi(line);
        else if (!strcmp(tag, "NAr3"))
          NEW_ARCANA_SLOT(ch, 3) = atoi(line);
        else if (!strcmp(tag, "NecC"))
          NECROMANCER_CAST_TYPE(ch) = atoi(line);
        break;

      case 'O':
        if (!strcmp(tag, "OraM"))
          ch->player_specials->saved.oracle_mystery = atoi(line);
        else if (!strcmp(tag, "OraC"))
          ch->player_specials->saved.oracle_curse = atoi(line);
        else if (!strcmp(tag, "OrWv"))
        {
          long long day = 0;
          sscanf(line, "%lld %d %d %d %d", &day,
                 &ch->player_specials->saved.oracle_waves_uses[0],
                 &ch->player_specials->saved.oracle_waves_uses[1],
                 &ch->player_specials->saved.oracle_waves_uses[2],
                 &ch->player_specials->saved.oracle_waves_uses[3]);
          ch->player_specials->saved.oracle_waves_day = (time_t)day;
        }
        else if (!strcmp(tag, "OrSt"))
        {
          long long day = 0;
          sscanf(line, "%lld %d %d %d %d %d", &day,
                 &ch->player_specials->saved.oracle_stone_uses[0],
                 &ch->player_specials->saved.oracle_stone_uses[1],
                 &ch->player_specials->saved.oracle_stone_uses[2],
                 &ch->player_specials->saved.oracle_stone_uses[3],
                 &ch->player_specials->saved.oracle_stone_uses[4]);
          ch->player_specials->saved.oracle_stone_day = (time_t)day;
        }
        else if (!strcmp(tag, "OrNa"))
        {
          long long day = 0;
          sscanf(line, "%lld %d %d", &day,
                 &ch->player_specials->saved.oracle_nature_uses[0],
                 &ch->player_specials->saved.oracle_nature_uses[1]);
          ch->player_specials->saved.oracle_nature_day = (time_t)day;
        }
        else if (!strcmp(tag, "OrHv"))
        {
          long long day = 0;
          sscanf(line, "%lld %d %d %d %d %d %d", &day,
                 &ch->player_specials->saved.oracle_heavens_uses[0],
                 &ch->player_specials->saved.oracle_heavens_uses[1],
                 &ch->player_specials->saved.oracle_heavens_uses[2],
                 &ch->player_specials->saved.oracle_heavens_uses[3],
                 &ch->player_specials->saved.oracle_heavens_uses[4],
                 &ch->player_specials->saved.oracle_heavens_uses[5]);
          ch->player_specials->saved.oracle_heavens_day = (time_t)day;
        }
        else if (!strcmp(tag, "OrFl"))
        {
          long long day = 0;
          sscanf(line, "%lld %d %d %d %d %d", &day,
                 &ch->player_specials->saved.oracle_flame_uses[0],
                 &ch->player_specials->saved.oracle_flame_uses[1],
                 &ch->player_specials->saved.oracle_flame_uses[2],
                 &ch->player_specials->saved.oracle_flame_uses[3],
                 &ch->player_specials->saved.oracle_flame_uses[4]);
          ch->player_specials->saved.oracle_flame_day = (time_t)day;
        }
        else if (!strcmp(tag, "OrBn"))
        {
          long long day = 0;
          sscanf(line, "%lld %d %d %d %d %d %d", &day,
                 &ch->player_specials->saved.oracle_bones_uses[0],
                 &ch->player_specials->saved.oracle_bones_uses[1],
                 &ch->player_specials->saved.oracle_bones_uses[2],
                 &ch->player_specials->saved.oracle_bones_uses[3],
                 &ch->player_specials->saved.oracle_bones_uses[4],
                 &ch->player_specials->saved.oracle_bones_uses[5]);
          ch->player_specials->saved.oracle_bones_day = (time_t)day;
        }
        else if (!strcmp(tag, "OrLu"))
        {
          long long day = 0;
          sscanf(line, "%lld %d %d %d %d %d", &day,
                 &ch->player_specials->saved.oracle_life_uses[0],
                 &ch->player_specials->saved.oracle_life_uses[1],
                 &ch->player_specials->saved.oracle_life_uses[2],
                 &ch->player_specials->saved.oracle_life_uses[3],
                 &ch->player_specials->saved.oracle_life_uses[4]);
          ch->player_specials->saved.oracle_life_day = (time_t)day;
        }
        else if (!strcmp(tag, "OrBu"))
        {
          long long day = 0;
          sscanf(line, "%lld %d %d %d %d", &day,
                 &ch->player_specials->saved.oracle_battle_uses[0],
                 &ch->player_specials->saved.oracle_battle_uses[1],
                 &ch->player_specials->saved.oracle_battle_uses[2],
                 &ch->player_specials->saved.oracle_battle_uses[3]);
          ch->player_specials->saved.oracle_battle_day = (time_t)day;
        }
        else if (!strcmp(tag, "OrWf"))
          ch->player_specials->saved.oracle_weapon_family = atoi(line);
        else if (!strcmp(tag, "OrCd"))
          ch->player_specials->saved.oracle_curse_ready = (time_t)atoll(line);
        else if (!strcmp(tag, "OraR"))
          sscanf(line, "%d %d %d %d %d %d",
                 &ch->player_specials->saved.oracle_revelations[0],
                 &ch->player_specials->saved.oracle_revelations[1],
                 &ch->player_specials->saved.oracle_revelations[2],
                 &ch->player_specials->saved.oracle_revelations[3],
                 &ch->player_specials->saved.oracle_revelations[4],
                 &ch->player_specials->saved.oracle_revelations[5]);
        else if (!strcmp(tag, "Olc "))
          GET_OLC_ZONE(ch) = atoi(line);
        break;

      case 'P':
        if (!strcmp(tag, "Page"))
          GET_PAGE_LENGTH(ch) = atoi(line);
        else if (!strcmp(tag, "Pass"))
          strcpy(GET_PASSWD(ch), line);
        else if (!strcmp(tag, "Potn"))
          load_potions_new(fl, ch);
        else if (!strcmp(tag, "Plyd"))
          ch->player.time.played = atoi(line);
        else if (!strcmp(tag, "PreB"))
          GET_PREMADE_BUILD_CLASS(ch) = atoi(line);
        else if (!strcmp(tag, "Pryg"))
          load_praying(fl, ch);
        else if (!strcmp(tag, "Prgm"))
          load_praying_metamagic(fl, ch);
        else if (!strcmp(tag, "Pryd"))
          load_prayed(fl, ch);
        else if (!strcmp(tag, "Prdm"))
          load_prayed_metamagic(fl, ch);
        else if (!strcmp(tag, "Pryt"))
          load_praytimes(fl, ch);
        else if (!strcmp(tag, "PfIn"))
          POOFIN(ch) = strdup(line);
        else if (!strcmp(tag, "PfOt"))
          POOFOUT(ch) = strdup(line);
        else if (!strcmp(tag, "Pref"))
        {
          if (sscanf(line, "%s %s %s %s", f1, f2, f3, f4) == 4)
          {
            PRF_FLAGS(ch)
            [0] = asciiflag_conv(f1);
            PRF_FLAGS(ch)
            [1] = asciiflag_conv(f2);
            PRF_FLAGS(ch)
            [2] = asciiflag_conv(f3);
            PRF_FLAGS(ch)
            [3] = asciiflag_conv(f4);
          }
          else
            PRF_FLAGS(ch)
          [0] = asciiflag_conv(f1);
        }
        else if (!strcmp(tag, "PrQu"))
          load_spell_prep_queue(fl, ch);
        else if (!strcmp(tag, "PCAr"))
          GET_PREFERRED_ARCANE(ch) = atoi(line);
        else if (!strcmp(tag, "PCMa"))
        {
          int selected = atoi(line);
          GET_PREFERRED_MARTIAL(ch) = valid_preferred_class(PREFERRED_MARTIAL, selected)
                                          ? selected : CLASS_UNDEFINED;
        }
        else if (!strcmp(tag, "PCDi"))
          GET_PREFERRED_DIVINE(ch) = atoi(line);
        else if (!strcmp(tag, "PSP "))
          load_HMVS(ch, line, LOAD_PSP);
        else if (!strcmp(tag, "PSRg"))
          GET_PSP_REGEN(ch) = atoi(line);
        else if (!strcmp(tag, "PsET"))
          GET_PSIONIC_ENERGY_TYPE(ch) = atoi(line);
        else if (!strcmp(tag, "PxDU"))
          PIXIE_DUST_USES(ch) = atoi(line);
        else if (!strcmp(tag, "PxDT"))
          PIXIE_DUST_TIMER(ch) = atoi(line);
        else if (!strcmp(tag, "Pers"))
          ch->player.personality = fread_string(fl, buf2);
        else if (!strcmp(tag, "PvPT"))
          GET_PVP_TIMER(ch) = atoi(line);
        else if (!strcmp(tag, "DvRc"))
          ch->player_specials->saved.last_device_recharge = atol(line);
        else if (!strcmp(tag, "Perk"))
          load_perks(fl, ch);
        else if (!strcmp(tag, "PPts"))
          load_perk_points(fl, ch);
        else if (!strcmp(tag, "PScC"))
        {
          if (sscanf(line, "%d", &i) == 1 && i >= 0 && i < NUM_CLASSES && is_caster_class(i))
            ch->char_specials.saved.practiced_spellcaster_classes[i] = TRUE;
        }
        else if (!strcmp(tag, "PStg"))
          ch->player_specials->saved.stage_info.current_stage = atoi(line);
        else if (!strcmp(tag, "PSXp"))
          ch->player_specials->saved.stage_info.stage_exp = atoi(line);
        else if (!strcmp(tag, "PMig"))
          ch->player_specials->saved.perk_legacy_migrated = (atoi(line) != 0);
        else if (!strcmp(tag, "PSMg"))
          ch->player_specials->saved.sorcerer_perks_migrated = (atoi(line) != 0);
        else if (!strcmp(tag, "PTog"))
          load_perk_toggles(fl, ch);
        else if (!strcmp(tag, "PKil"))
        {
          long timestamp;
          int used;
          if (sscanf(line, "%ld %d", &timestamp, &used) == 2)
          {
            ch->player_specials->saved.perfect_kill_last_combat = (time_t)timestamp;
            ch->player_specials->saved.perfect_kill_used = (used != 0);
          }
        }
        else if (!strcmp(tag, "PCBr"))
        {
          long timestamp;
          int used;
          if (sscanf(line, "%ld %d", &timestamp, &used) == 2)
          {
            ch->player_specials->saved.chimeric_breath_last_combat = (time_t)timestamp;
            ch->player_specials->saved.chimeric_breath_used = (used != 0);
          }
        }
        else if (!strcmp(tag, "PCSc"))
        {
          long timestamp;
          int used;
          if (sscanf(line, "%ld %d", &timestamp, &used) == 2)
          {
            ch->player_specials->saved.cascade_last_combat = (time_t)timestamp;
            ch->player_specials->saved.cascade_used = (used != 0);
          }
        }
        else if (!strcmp(tag, "PASC"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.stable_circuitry_ii_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PAFR"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.field_recompiler_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PAFI"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.flash_insight_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PAEI"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.emergency_infusion_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PAFB"))
        {
          int bonus;
          long timestamp;
          if (sscanf(line, "%d %ld", &bonus, &timestamp) == 2)
          {
            ch->player_specials->saved.flash_insight_bonus = bonus;
            ch->player_specials->saved.flash_insight_expires = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PAFS"))
        {
          int enabled;
          if (sscanf(line, "%d", &enabled) == 1)
          {
            ch->player_specials->saved.flash_insight_survival_only = (enabled != 0);
          }
        }
        else if (!strcmp(tag, "PAAP"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.aegis_protocol_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PASI"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.soulbound_infusion_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PASM"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.siege_frame_slam_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PAOM"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.omni_forge_commander_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PAOF"))
        {
          int enabled;
          if (sscanf(line, "%d", &enabled) == 1)
          {
            ch->player_specials->saved.omni_forge_free_command = (enabled != 0);
          }
        }
        else if (!strcmp(tag, "PMxS"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.maximize_spell_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PEmS"))
        {
          long timestamp;
          int uses;
          /* Try new format first (cooldown + uses) */
          if (sscanf(line, "%ld %d", &timestamp, &uses) == 2)
          {
            ch->player_specials->saved.empower_spell_cooldown = (time_t)timestamp;
            ch->player_specials->saved.empower_spell_uses = uses;
          }
          /* Fall back to old format (just cooldown) for backwards compatibility */
          else if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.empower_spell_cooldown = (time_t)timestamp;
            /* If on cooldown, assume 0 uses; otherwise assume full charges */
            ch->player_specials->saved.empower_spell_uses = (timestamp > time(0)) ? 0 : 2;
          }
        }
        else if (!strcmp(tag, "PMoE"))
        {
          int element_type;
          if (sscanf(line, "%d", &element_type) == 1)
          {
            ch->player_specials->saved.master_of_elements_type = element_type;
          }
        }
        else if (!strcmp(tag, "PwSt"))
        {
          int power_strike_value;
          if (sscanf(line, "%d", &power_strike_value) == 1)
          {
            ch->player_specials->saved.power_strike = power_strike_value;
          }
        }
        else if (!strcmp(tag, "PPsS"))
        {
          long timestamp;
          int uses, active;
          if (sscanf(line, "%ld %d %d", &timestamp, &uses, &active) == 3)
          {
            ch->player_specials->saved.persistent_spell_cooldown = (time_t)timestamp;
            ch->player_specials->saved.persistent_spell_uses = uses;
            ch->player_specials->saved.persistent_spell_active = (active != 0);
          }
        }
        else if (!strcmp(tag, "PSpE"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.split_enchantment_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PDCt"))
        {
          int timer;
          if (sscanf(line, "%d", &timer) == 1)
          {
            ch->player_specials->saved.defensive_casting_timer = timer;
          }
        }
        else if (!strcmp(tag, "PARc"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.arcane_recovery_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PSSt"))
        {
          int timer;
          if (sscanf(line, "%d", &timer) == 1)
          {
            ch->player_specials->saved.spell_shield_timer = timer;
          }
        }
        else if (!strcmp(tag, "PSSc"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.spell_shield_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PVSt"))
        {
          int timer;
          if (sscanf(line, "%d", &timer) == 1)
          {
            ch->player_specials->saved.void_strike_timer = timer;
          }
        }
        else if (!strcmp(tag, "PVSc"))
        {
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            ch->player_specials->saved.void_strike_cooldown = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "PFSt"))
        {
          int timer;
          if (sscanf(line, "%d", &timer) == 1)
          {
            ch->player_specials->saved.firesnake_timer = timer;
          }
        }
        else if (!strcmp(tag, "PEEt"))
        {
          int timer, type;
          if (sscanf(line, "%d %d", &timer, &type) == 2)
          {
            ch->player_specials->saved.elemental_embodiment_timer = timer;
            ch->player_specials->saved.elemental_embodiment_type = type;
          }
        }
        else if (!strcmp(tag, "PMRd"))
        {
          long timestamp;
          int uses;
          /* Load metamagic reduction cooldown and uses */
          if (sscanf(line, "%ld %d", &timestamp, &uses) == 2)
          {
            ch->player_specials->saved.metamagic_reduction_cooldown = (time_t)timestamp;
            ch->player_specials->saved.metamagic_reduction_uses = uses;
          }
          /* If no saved data, initialize to 2 uses available */
          else
          {
            ch->player_specials->saved.metamagic_reduction_uses = 2;
            ch->player_specials->saved.metamagic_reduction_cooldown = 0;
          }
        }
        else if (!strcmp(tag, "PEMa"))
        {
          long timestamp;
          int active;
          /* Load elemental mastery cooldown and active state */
          if (sscanf(line, "%ld %d", &timestamp, &active) == 2)
          {
            ch->player_specials->saved.elemental_mastery_cooldown = (time_t)timestamp;
            ch->player_specials->saved.elemental_mastery_active = (active != 0);
          }
        }
        break;

      case 'Q':
        if (!strcmp(tag, "Qstp"))
          GET_QUESTPOINTS(ch) = atoi(line);
        else if (!strcmp(tag, "Qpnt"))
          GET_QUESTPOINTS(ch) = atoi(line); /* Backward compatibility */
        else if (!strcmp(tag, "Qcur"))
          GET_QUEST(ch, 0) = atoi(line);
        else if (!strcmp(tag, "Qcu1"))
          GET_QUEST(ch, 1) = atoi(line);
        else if (!strcmp(tag, "Qcu2"))
          GET_QUEST(ch, 2) = atoi(line);
        else if (!strcmp(tag, "Qcu3"))
          GET_QUEST(ch, RELIGION_QUEST_SLOT) = atoi(line);
        else if (!strcmp(tag, "Qcnt"))
          GET_QUEST_COUNTER(ch, 0) = atoi(line);
        else if (!strcmp(tag, "Qcn1"))
          GET_QUEST_COUNTER(ch, 1) = atoi(line);
        else if (!strcmp(tag, "Qcn2"))
          GET_QUEST_COUNTER(ch, 2) = atoi(line);
        else if (!strcmp(tag, "Qcn3"))
          GET_QUEST_COUNTER(ch, RELIGION_QUEST_SLOT) = atoi(line);
        else if (!strcmp(tag, "Qtim"))
          GET_QUEST_TIME(ch, 0) = atoi(line);
        else if (!strcmp(tag, "Qti1"))
          GET_QUEST_TIME(ch, 1) = atoi(line);
        else if (!strcmp(tag, "Qti2"))
          GET_QUEST_TIME(ch, 2) = atoi(line);
        else if (!strcmp(tag, "Qti3"))
          GET_QUEST_TIME(ch, RELIGION_QUEST_SLOT) = atoi(line);
        else if (!strcmp(tag, "Qest"))
          load_quests(fl, ch);
        else if (!strcmp(tag, "QSvy"))
          GET_QUIT_SURVEY_DONE(ch) = atoi(line);
        break;

      case 'R':
        if (!strcmp(tag, "RsPn"))
          ch->player_specials->restring_pending = atoi(line) != 0;
        if (!strcmp(tag, "RlCd"))
        {
          if (!religion_load_player_cooldowns(ch, line))
            log("SYSERR: Invalid religion cooldown record for %s.", name);
        }
        if (!strcmp(tag, "RlSt"))
        {
          if (!religion_load_player_standing(ch, line))
            log("SYSERR: Invalid religion Standing record for %s.", name);
        }
        if (!strcmp(tag, "Race"))
          GET_REAL_RACE(ch) = atoi(line);
        if (!strcmp(tag, "RacR"))
          ch->player_specials->saved.new_race_stats = atoi(line);
        else if (!strcmp(tag, "Room"))
          GET_LOADROOM(ch) = atoi(line);
        else if (!strcmp(tag, "Res1"))
          GET_REAL_RESISTANCES(ch, 1) = atoi(line);
        else if (!strcmp(tag, "Res2"))
          GET_REAL_RESISTANCES(ch, 2) = atoi(line);
        else if (!strcmp(tag, "Res3"))
          GET_REAL_RESISTANCES(ch, 3) = atoi(line);
        else if (!strcmp(tag, "Res4"))
          GET_REAL_RESISTANCES(ch, 4) = atoi(line);
        else if (!strcmp(tag, "Res5"))
          GET_REAL_RESISTANCES(ch, 5) = atoi(line);
        else if (!strcmp(tag, "Res6"))
          GET_REAL_RESISTANCES(ch, 6) = atoi(line);
        else if (!strcmp(tag, "Res7"))
          GET_REAL_RESISTANCES(ch, 7) = atoi(line);
        else if (!strcmp(tag, "Res8"))
          GET_REAL_RESISTANCES(ch, 8) = atoi(line);
        else if (!strcmp(tag, "Res9"))
          GET_REAL_RESISTANCES(ch, 9) = atoi(line);
        else if (!strcmp(tag, "ResA"))
          GET_REAL_RESISTANCES(ch, 10) = atoi(line);
        else if (!strcmp(tag, "ResB"))
          GET_REAL_RESISTANCES(ch, 11) = atoi(line);
        else if (!strcmp(tag, "ResC"))
          GET_REAL_RESISTANCES(ch, 12) = atoi(line);
        else if (!strcmp(tag, "ResD"))
          GET_REAL_RESISTANCES(ch, 13) = atoi(line);
        else if (!strcmp(tag, "ResE"))
          GET_REAL_RESISTANCES(ch, 14) = atoi(line);
        else if (!strcmp(tag, "ResF"))
          GET_REAL_RESISTANCES(ch, 15) = atoi(line);
        else if (!strcmp(tag, "ResG"))
          GET_REAL_RESISTANCES(ch, 16) = atoi(line);
        else if (!strcmp(tag, "ResH"))
          GET_REAL_RESISTANCES(ch, 17) = atoi(line);
        else if (!strcmp(tag, "ResI"))
          GET_REAL_RESISTANCES(ch, 18) = atoi(line);
        else if (!strcmp(tag, "ResJ"))
          GET_REAL_RESISTANCES(ch, 19) = atoi(line);
        else if (!strcmp(tag, "ResK"))
          GET_REAL_RESISTANCES(ch, 20) = atoi(line);
        else if (!strcmp(tag, "RSc1"))
          GET_1ST_RESTRICTED_SCHOOL(ch) = atoi(line);
        else if (!strcmp(tag, "RSc2"))
          GET_2ND_RESTRICTED_SCHOOL(ch) = atoi(line);
        else if (!strcmp(tag, "RetC"))
          GET_RETAINER_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "BDsU"))
          GET_BONUS_DOMAIN_SLOTS_USED(ch) = atoi(line);
        else if (!strcmp(tag, "BDsT"))
          GET_BONUS_DOMAIN_REGEN_TIMER(ch) = atoi(line);
        else if (!strcmp(tag, "BSlU"))
          GET_BONUS_SLOTS_USED(ch) = atoi(line);
        else if (!strcmp(tag, "BSlT"))
          GET_BONUS_SLOTS_REGEN_TIMER(ch) = atoi(line);
        else if (!strcmp(tag, "RM00"))
          GET_CRAFT(ch).refining_materials[0][0] = atoi(line);
        else if (!strcmp(tag, "RM01"))
          GET_CRAFT(ch).refining_materials[0][1] = atoi(line);
        else if (!strcmp(tag, "RM10"))
          GET_CRAFT(ch).refining_materials[1][0] = atoi(line);
        else if (!strcmp(tag, "RM11"))
          GET_CRAFT(ch).refining_materials[1][1] = atoi(line);
        else if (!strcmp(tag, "RM20"))
          GET_CRAFT(ch).refining_materials[2][0] = atoi(line);
        else if (!strcmp(tag, "RM21"))
          GET_CRAFT(ch).refining_materials[2][1] = atoi(line);
        else if (!strcmp(tag, "RRs0"))
          GET_CRAFT(ch).refining_result[0] = atoi(line);
        else if (!strcmp(tag, "RRs1"))
          GET_CRAFT(ch).refining_result[1] = atoi(line);
        else if (!strcmp(tag, "RfBQ"))
          GET_CRAFT(ch).refining_batch_quantity = atoi(line);
        else if (!strcmp(tag, "RSSz"))
          GET_CRAFT(ch).new_size = atoi(line);
        else if (!strcmp(tag, "RSMT"))
          GET_CRAFT(ch).resize_mat_type = atoi(line);
        else if (!strcmp(tag, "RSMN"))
          GET_CRAFT(ch).resize_mat_num = atoi(line);
        break;

      case 'S':
        if (!strcmp(tag, "SvFm"))
          load_sivak_form(ch, line, fl);
        else if (!strcmp(tag, "SvAc"))
          sscanf(line, "%llu", &ch->player_specials->saved.sivak_active_form);
        if (!strcmp(tag, "Sex "))
          GET_SEX(ch) = atoi(line);
        else if (!strcmp(tag, "SBld"))
          GET_BLOODLINE_SUBTYPE(ch) = atoi(line);
        else if (!strcmp(tag, "SclF"))
        {
          sscanf(line, "%d %s", &i, f1);
          if (i < 0 || i >= NUM_SFEATS)
          {
            log("load_char: %s school feat record out of range: %s", GET_NAME(ch), line);
            break;
          }
          ch->char_specials.saved.school_feats[i] = asciiflag_conv(f1);
        }
        else if (!strcmp(tag, "Scrl"))
          load_scrolls(fl, ch);
        else if (!strcmp(tag, "Scrg"))
          GET_SCROUNGE_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "ScrW"))
          GET_SCREEN_WIDTH(ch) = atoi(line);
        else if (!strcmp(tag, "SpWC"))
          GET_SPIRITUAL_WEAPON_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "IrMC"))
          GET_IRRESISTIBLE_MAGIC_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "QkCs"))
          GET_QUICK_CAST_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "SpRc"))
          GET_SPELL_RECALL_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "CoAw"))
          GET_COSMIC_AWARENESS_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "Skil"))
          load_skills(fl, ch);
        else if (!strcmp(tag, "SklF"))
          load_skill_focus(fl, ch);
        else if (!strcmp(tag, "SpAb"))
          load_spec_abil(fl, ch);
        else if (!strcmp(tag, "Spek"))
          SPEAKING(ch) = atoi(line);
        else if (!strcmp(tag, "SPEl"))
          ch->player_specials->saved.summoner_preferred_element = atoi(line);
        else if (!strcmp(tag, "SpRs"))
          GET_REAL_SPELL_RES(ch) = atoi(line);
        else if (!strcmp(tag, "Size"))
          GET_REAL_SIZE(ch) = atoi(line);
        else if (!strcmp(tag, "Stav"))
          load_staves(fl, ch);
        else if (!strcmp(tag, "Slyr"))
          GET_SLAYER_JUDGEMENT(ch) = atoi(line);
        else if (!strcmp(tag, "SySt"))
          HAS_SET_STATS_STUDY(ch) = atoi(line);
        else if (!strcmp(tag, "Str "))
          load_HMVS(ch, line, LOAD_STRENGTH);
        else if (!strcmp(tag, "SSch"))
          GET_SPECIALTY_SCHOOL(ch) = atoi(line);
        else if (!strcmp(tag, "SpNM"))
          GET_NSUPPLY_NUM_MADE(ch) = atoi(line);
        else if (!strcmp(tag, "SpCd"))
          GET_NSUPPLY_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "SuSl"))
        {
          /* Load supply contract slot: slot_idx type recipe variant quantity reward difficulty time_limit reputation expiration */
          int slot_idx, contract_type, recipe, variant, quantity, reward, difficulty_modifier,
              time_limit, reputation_requirement;
          long expiration_time;
          if (sscanf(line, "%d %d %d %d %d %d %d %d %d %ld", &slot_idx, &contract_type, &recipe,
                     &variant, &quantity, &reward, &difficulty_modifier, &time_limit,
                     &reputation_requirement, &expiration_time) == 10)
          {
            if (slot_idx >= 0 && slot_idx < 5)
            {
              GET_CRAFT(ch).supply_slot_active[slot_idx] = true;
              GET_CRAFT(ch).supply_slots[slot_idx].contract_id = slot_idx + 1;
              GET_CRAFT(ch).supply_slots[slot_idx].contract_type = contract_type;
              GET_CRAFT(ch).supply_slots[slot_idx].recipe = recipe;
              GET_CRAFT(ch).supply_slots[slot_idx].variant = variant;
              GET_CRAFT(ch).supply_slots[slot_idx].quantity = quantity;
              GET_CRAFT(ch).supply_slots[slot_idx].reward = reward;
              GET_CRAFT(ch).supply_slots[slot_idx].difficulty_modifier = difficulty_modifier;
              GET_CRAFT(ch).supply_slots[slot_idx].time_limit = time_limit;
              GET_CRAFT(ch).supply_slots[slot_idx].reputation_requirement = reputation_requirement;
              GET_CRAFT(ch).supply_slots[slot_idx].expiration_time = (time_t)expiration_time;
              GET_CRAFT(ch).supply_slots[slot_idx].description =
                  NULL; /* Will be loaded separately */
              GET_CRAFT(ch).supply_slots[slot_idx].requirements =
                  NULL; /* Will be loaded separately */
            }
          }
        }
        else if (!strcmp(tag, "SuSD"))
        {
          /* Load supply slot description: slot_idx description */
          int slot_idx;
          char desc_buf[MAX_INPUT_LENGTH];
          if (sscanf(line, "%d %[^\r\n]", &slot_idx, desc_buf) == 2)
          {
            if (slot_idx >= 0 && slot_idx < 5 && GET_CRAFT(ch).supply_slot_active[slot_idx])
            {
              if (GET_CRAFT(ch).supply_slots[slot_idx].description)
                free(GET_CRAFT(ch).supply_slots[slot_idx].description);
              GET_CRAFT(ch).supply_slots[slot_idx].description = strdup(desc_buf);
            }
          }
        }
        else if (!strcmp(tag, "SuSR"))
        {
          /* Load supply slot requirements: slot_idx requirements */
          int slot_idx;
          char req_buf[MAX_INPUT_LENGTH];
          if (sscanf(line, "%d %[^\r\n]", &slot_idx, req_buf) == 2)
          {
            if (slot_idx >= 0 && slot_idx < 5 && GET_CRAFT(ch).supply_slot_active[slot_idx])
            {
              if (GET_CRAFT(ch).supply_slots[slot_idx].requirements)
                free(GET_CRAFT(ch).supply_slots[slot_idx].requirements);
              GET_CRAFT(ch).supply_slots[slot_idx].requirements = strdup(req_buf);
            }
          }
        }
        else if (!strcmp(tag, "SuLR"))
          GET_CRAFT(ch).supply_slots_last_refresh = (time_t)atol(line);
        else if (!strcmp(tag, "SuNR"))
          GET_CRAFT(ch).supply_slots_next_refresh = (time_t)atol(line);
        else if (!strcmp(tag, "SuCD"))
        {
          /* Load supply slot cooldowns: slot_idx timestamp */
          int slot_idx;
          long timestamp;
          if (sscanf(line, "%d %ld", &slot_idx, &timestamp) == 2)
          {
            if (slot_idx >= 0 && slot_idx < 5)
            {
              GET_CRAFT(ch).supply_slot_cooldowns[slot_idx] = (time_t)timestamp;
            }
          }
        }
        else if (!strcmp(tag, "SuRT"))
        {
          /* Old format - supply order request times - convert to new cooldown system */
          /* When loading old data, if any timestamps exist within 2 hours, set cooldown */
          int req_idx;
          long timestamp;
          if (sscanf(line, "%d %ld", &req_idx, &timestamp) == 2)
          {
            time_t now = time(NULL);
            time_t req_time = (time_t)timestamp;
            if (req_time > 0 && (now - req_time) < 7200)
            {
              /* Old request is still within cooldown window */
              if (GET_CRAFT(ch).supply_cooldown_start_time == 0 ||
                  req_time < GET_CRAFT(ch).supply_cooldown_start_time)
              {
                GET_CRAFT(ch).supply_cooldown_start_time = req_time;
              }
              GET_CRAFT(ch).supply_orders_completed_count++;
            }
          }
        }
        else if (!strcmp(tag, "SuCS"))
        {
          /* Load supply order cooldown start time */
          long timestamp;
          if (sscanf(line, "%ld", &timestamp) == 1)
          {
            GET_CRAFT(ch).supply_cooldown_start_time = (time_t)timestamp;
          }
        }
        else if (!strcmp(tag, "SuCC"))
        {
          /* Load supply order completion count */
          GET_CRAFT(ch).supply_orders_completed_count = atoi(line);
        }
        break;

      case 'T':
        if (!strcmp(tag, "Tmpl"))
          GET_TEMPLATE(ch) = atoi(line);
        else if (!strcmp(tag, "Tlpt"))
          GET_TALENT_POINTS(ch) = atoi(line);
        else if (!strcmp(tag, "Tlbt"))
        {
          /* Legacy bitset: store and migrate into rank array (rank 1 if bit set) */
          unsigned int b1 = 0, b2 = 0;
          sscanf(line, "%u %u", &b1, &b2);
          ch->player_specials->saved.talents_bits[0] = b1;
          ch->player_specials->saved.talents_bits[1] = b2;
          {
            int t;
            for (t = 1; t < 64; t++)
            {
              unsigned int idx = (t / 32);
              unsigned int mask = (1U << (t % 32));
              if (((idx == 0 ? b1 : b2) & mask) && ch->player_specials->saved.talent_ranks[t] == 0)
                ch->player_specials->saved.talent_ranks[t] = 1;
            }
          }
        }
        else if (!strcmp(tag, "Tlrk"))
        {
          /* New rank array: pairs of (talent rank) across TALENT_MAX entries */
          /* Format: Tlrk: <t0> <t1> ... <tN> (we will actually use indices 1..TALENT_MAX-1) */
          int consumed = 0;
          const char *p = line;
          int val;
          int t;
          for (t = 0; t < TALENT_MAX; t++)
          {
            if (sscanf(p, "%d%n", &val, &consumed) == 1)
            {
              ch->player_specials->saved.talent_ranks[t] = (ubyte)MAX(0, MIN(255, val));
              p += consumed;
            }
            else
              break;
          }
        }
        else if (!strcmp(tag, "TEvo"))
          load_temp_evolutions(fl, ch);
        else if (!strcmp(tag, "Thir"))
          GET_COND(ch, THIRST) = atoi(line);
        else if (!strcmp(tag, "Thr1"))
          GET_REAL_SAVE(ch, 0) = atoi(line);
        else if (!strcmp(tag, "Thr2"))
          GET_REAL_SAVE(ch, 1) = atoi(line);
        else if (!strcmp(tag, "Thr3"))
          GET_REAL_SAVE(ch, 2) = atoi(line);
        else if (!strcmp(tag, "Thr4"))
          GET_REAL_SAVE(ch, 3) = atoi(line);
        else if (!strcmp(tag, "Thr5"))
          GET_REAL_SAVE(ch, 4) = atoi(line);
        else if (!strcmp(tag, "Titl"))
          GET_TITLE(ch) = strdup(line);
        else if (!strcmp(tag, "Trig") && CONFIG_SCRIPT_PLAYERS)
        {
          if ((t_rnum = real_trigger(atoi(line))) != NOTHING)
          {
            t = read_trigger(t_rnum);
            if (!SCRIPT(ch))
              CREATE(SCRIPT(ch), struct script_data, 1);
            add_trigger(SCRIPT(ch), t, -1);
          }
        }
        else if (!strcmp(tag, "Trns"))
          GET_TRAINS(ch) = atoi(line);
        else if (!strcmp(tag, "Todo"))
        {
          CREATE(GET_TODO(ch), struct txt_block, 1);
          struct txt_block *tmp = GET_TODO(ch);

          get_line(fl, line);
          while (*line != '~')
          {
            tmp->text = strdup(line);
            get_line(fl, line);

            if (*line != '~')
            {
              CREATE(tmp->next, struct txt_block, 1);
              tmp = tmp->next;
            }
          }
        }
        break;

      case 'U':
        if (!strcmp(tag, "UTF8") && ch->desc)
          ch->desc->pProtocol->pVariables[eMSDP_UTF_8]->ValueInt = atoi(line);
        break;

      case 'V':
        if (!strcmp(tag, "Vars"))
          read_saved_vars_ascii(fl, ch, atoi(line));
        else if (!strcmp(tag, "VitS"))
          VITAL_STRIKING(ch) = atoi(line);
        break;

      case 'W':
        if (!strcmp(tag, "Wate"))
          GET_WEIGHT(ch) = atoi(line);
        else if (!strcmp(tag, "Wand"))
          load_wands(fl, ch);
        else if (!strcmp(tag, "WhCd"))
          GET_WARLOCK_WHISPERS_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "WcCd"))
          GET_WARLOCK_CHAINS_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "WvCd"))
          GET_WARLOCK_VISIONS_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "WwCd"))
          GET_WARLOCK_WITCH_CONCENTRATION_COOLDOWN(ch) = atoi(line);
        else if (!strcmp(tag, "Wimp"))
          GET_WIMP_LEV(ch) = atoi(line);
        else if (!strcmp(tag, "Ward"))
          load_warding(fl, ch);
        else if (!strcmp(tag, "Wis "))
          GET_REAL_WIS(ch) = atoi(line);
        else if (!strcmp(tag, "WMat"))
        {
          /* Phase 4.5: Load wilderness material storage count */
          int material_count = atoi(line);
          if (material_count > 0 && material_count <= MAX_STORED_MATERIALS)
          {
            ch->player_specials->saved.stored_material_count = material_count;
            /* Reset all material slots to zero before loading */
            memset(ch->player_specials->saved.stored_materials, 0,
                   sizeof(ch->player_specials->saved.stored_materials));
          }
        }
        break;

      case 'X':
        if (!strcmp(tag, "XTrm"))
        {
          ch->player_specials->saved.color_256 = atoi(line);
          if (ch->desc)
            ch->desc->pProtocol->pVariables[eMSDP_256_COLORS]->ValueInt =
                ch->player_specials->saved.color_256;
        }
        break;

      default:
        snprintf(buf, sizeof(buf), "SYSERR: Unknown tag %s in pfile %s", tag, name);
      }
    }
  }

  resetCastingData(ch);
  CLOUDKILL(ch) = 0; // make sure init cloudkill burst
  DOOM(ch) = 0;      // make sure init creeping doom
  TENACIOUS_PLAGUE(ch) = 0;
  INCENDIARY(ch) = 0; // make sure init incendiary burst

  if (GET_CRAFT(ch).new_size)
  {
    GET_CRAFT_MAT(ch, GET_CRAFT(ch).resize_mat_type) += GET_CRAFT(ch).resize_mat_num;
    GET_CRAFT(ch).new_size = GET_CRAFT(ch).resize_mat_type = GET_CRAFT(ch).resize_mat_num =
        GET_CRAFT(ch).crafting_method = GET_CRAFT(ch).craft_duration = 0;
  }

  /* Backfill the new automatic class ability for existing Dragon Riders. */
  if (CLASS_LEVEL(ch, CLASS_DRAGONRIDER) > 0)
    HAS_REAL_FEAT(ch, FEAT_DRAGON_FLIGHT) = 1;

  /* Existing shifters also receive the new level-one class ability. */
  if (CLASS_LEVEL(ch, CLASS_SHIFTER) > 0)
    HAS_REAL_FEAT(ch, FEAT_SHIFTER_GUISE) = 1;

  /* Backfill all Irda racial feats for characters created before their introduction. */
  if (GET_REAL_RACE(ch) == DL_RACE_IRDA)
  {
    HAS_REAL_FEAT(ch, FEAT_IRDA_RACIAL_ADJUSTMENT) = 1;
    HAS_REAL_FEAT(ch, FEAT_IRDA_CHANGE_SHAPE) = 1;
    HAS_REAL_FEAT(ch, FEAT_AUGMENT_PHYSICALITY) = 1;
    HAS_REAL_FEAT(ch, FEAT_MIRAGE_FLARE) = 1;
  }

  clan_buff_runtime_login_begin(ch);
  reconcile_alter_self(ch);

  /* Legacy nonmagical race-only disguises must be reapplied using the new command.
   * Wildshape and other magical forms keep their existing mechanics. */
  if (GET_DISGUISE_RACE(ch) && !AFF_FLAGGED(ch, AFF_WILD_SHAPE) && !IS_MORPHED(ch))
    GET_DISGUISE_RACE(ch) = 0;
  affect_total(ch);

  /* initialization for imms */
  if (GET_LEVEL(ch) >= LVL_IMMORT)
  {
    ensure_default_imm_title(ch);
    for (i = 1; i < MAX_SKILLS; i++)
      GET_SKILL(ch, i) = 100;
    for (i = 1; i <= MAX_ABILITIES; i++)
      GET_ABILITY(ch, i) = 40;
    GET_COND(ch, HUNGER) = -1;
    GET_COND(ch, THIRST) = -1;
    GET_COND(ch, DRUNK) = -1;
  }

  /* Initialize material storage if not present (for existing characters) */
  if (ch->player_specials && ch->player_specials->saved.stored_material_count == 0)
  {
    init_material_storage(ch);
  }

  /* Initialize craft variant if invalid (for existing characters) */
  if (GET_CRAFT(ch).crafting_item_type == 0 && GET_CRAFT(ch).craft_variant != -1)
  {
    GET_CRAFT(ch).craft_variant = -1; // Ensure proper initialization
  }

  if (!epic_destiny_digest_loaded_file(fl,ch->player_specials->legacy_pfile_digest)) {
    fclose(fl); return -1;
  }
  ch->player_specials->legacy_pfile_digest_valid = true;
  fclose(fl);
  ch->player_specials->destiny_load_failed = false;
  /* Recovery may need the checked saver before the caller receives our return
   * value. Bind its native index and reconcile authoritative clan mirrors first. */
  GET_PFILEPOS(ch) = id;
  auto_select_preferred_classes(ch);
  clan_persistence_reconcile_player(ch);
  if (!epic_destiny_player_restore(ch, filename)) return -1;
  religion_tasks_restore(ch);
  religion_blessing_restore(ch);
  if (!epic_destiny_flush(ch)) log("DESTINY: %s has pending activity receipts",GET_NAME(ch));
  return (id);
}

/* Write the vital data of a player to the player file. */

/* Keep long player descriptions intact in the shared serialization stream. */
static bool player_write_string_field(FILE *fl, const char *name, const char *value)
{
  char *stripped;
  bool ok;
  if (!value || !*value) return true;
  stripped = strdup(value);
  if (!stripped) return false;
  strip_cr(stripped);
  ok = fprintf(fl, "%s:\n%s~\n", name, stripped) >= 0;
  free(stripped);
  return ok;
}

/* Save the room vnum, not the transient room index. The idle void keeps the
 * actual location in was_in_room. Staff-assigned load rooms take precedence. */
static void capture_login_room(struct char_data *ch)
{
  room_rnum location;
  if (PLR_FLAGGED(ch, PLR_LOADROOM)) return;
  location = IN_ROOM(ch);
  if (location == 1 && VALID_ROOM_RNUM(GET_WAS_IN(ch)))
    location = GET_WAS_IN(ch);
  if (VALID_ROOM_RNUM(location))
    GET_LOADROOM(ch) = GET_ROOM_VNUM(location);
}

/* This is the ASCII Player Files save routine. */
void save_char(struct char_data *ch, int mode)
{
  (void)save_char_checked(ch, mode);
}

bool save_char_checked(struct char_data *ch, int mode)
{
  bool saved = false;
  FILE *fl = NULL;
  char filename[40] = {'\0'}, bits[127] = {'\0'}, bits2[127] = {'\0'}, bits3[127] = {'\0'},
       bits4[127] = {'\0'};
  int i = 0, j = 0, id = 0, save_index = FALSE;
  struct affected_type *aff = NULL;
  int legendary_saved_hp,legendary_saved_move,legendary_saved_psp;
  struct affected_type tmp_aff[MAX_AFFECT] = {{0}};
  struct damage_reduction_type *tmp_dr = NULL, *cur_dr = NULL;
  struct obj_data *char_eq[NUM_WEARS] = {NULL};
  trig_data *t = NULL;
  struct mud_event_data *pMudEvent = NULL;

  char *write_buffer = NULL;
  size_t buffer_used = 0;

  /* Performance timing */
  struct timeval start_time, end_time;
  gettimeofday(&start_time, NULL);

  if (IS_NPC(ch) || GET_PFILEPOS(ch) < 0 || ch->legendary_serializing)
    return false;
  if (!epic_destiny_player_valid(ch, NULL, 0))
  {
    log("SYSERR: Refusing to overwrite invalid destiny state for %s", GET_NAME(ch));
    return false;
  }
  if (!epic_destiny_player_checkpoint(ch)) return false;
  if (!clan_persistence_before_player_save(ch)) return false;

/* Direct helper writers and tagged fields share one ordered memory stream. */
#define BUFFER_WRITE(...) do { if (fprintf(fl, __VA_ARGS__) < 0) goto restore_character; } while (0)

  /* If ch->desc is not null, then update session data before saving. */
  if (ch->desc)
  {
    if (*ch->desc->host)
    {
      if (!GET_HOST(ch))
        GET_HOST(ch) = strdup(ch->desc->host);
      else if (GET_HOST(ch) && strcmp(GET_HOST(ch), ch->desc->host))
      {
        free(GET_HOST(ch));
        GET_HOST(ch) = strdup(ch->desc->host);
      }
    }

    /* Only update the time.played and time.logon if the character is playing. */
    if (STATE(ch->desc) == CON_PLAYING)
    {
      ch->player.time.played += time(0) - ch->player.time.logon;
      ch->player.time.logon = time(0);
    }
  }

  /* any problems with file handling? */
  if (!get_filename(filename, sizeof(filename), PLR_FILE, GET_NAME(ch)))
  {
    return false;
  }
  fl = open_memstream(&write_buffer, &buffer_used);
  if (!fl) return false;
  legendary_saved_hp=GET_HIT(ch);legendary_saved_move=GET_MOVE(ch);legendary_saved_psp=GET_PSP(ch);
  ch->legendary_serializing=true;

  /* Unaffect everything a character can be affected by. */
  for (i = 0; i < NUM_WEARS; i++)
  {
    if (GET_EQ(ch, i))
    {
      char_eq[i] = unequip_char(ch, i);
#ifndef NO_EXTRANEOUS_TRIGGERS
      remove_otrigger(char_eq[i], ch);
#endif
    }
    else
      char_eq[i] = NULL;
  }

  for (aff = ch->affected, i = 0; i < MAX_AFFECT; i++)
  {
    if (aff)
    {
      tmp_aff[i] = *aff;
      for (j = 0; j < AF_ARRAY_MAX; j++)
        tmp_aff[i].bitvector[j] = aff->bitvector[j];
      tmp_aff[i].next = 0;
      aff = aff->next;
    }
    else
    {
      new_affect(&(tmp_aff[i]));
      tmp_aff[i].next = 0;
    }
  }

  /* Save off the dr since that is attached to affects (i.e. stoneskin will
   * create a dr structure that is loosely coupled to the affect for the spell.
   * If the spell affect is removed, however, the stoneskin dr is dropped.)
   * This only counts for dr where spell is != 0. */
  if (ch && GET_DR(ch) != NULL)
  {
    for (cur_dr = GET_DR(ch); cur_dr != NULL; cur_dr = cur_dr->next)
    {
      if (cur_dr->spell != 0)
      {
        struct damage_reduction_type *tmp;

        CREATE(tmp, struct damage_reduction_type, 1);
        *tmp = *cur_dr;
        tmp->next = tmp_dr;
        tmp_dr = tmp;
      }
    }
  }

  /* Remove the affections so that the raw values are stored; otherwise the
   * effects are doubled when the char logs back in. */

  while (ch->affected)
    affect_remove(ch, ch->affected);

  if ((i >= MAX_AFFECT) && aff && aff->next)
    log("SYSERR: WARNING: OUT OF STORE ROOM FOR AFFECTED TYPES!!!");

  ch->aff_abils = ch->real_abils;
  reset_char_points(ch);

  /* Make sure size doesn't go over/under caps */

  /* end char_to_store code */

  /* Progress belongs in the pfile. Temporal state and the award recovery
   * snapshot live in SQL; do not serialize cooldowns or daily activity here. */
  if (!epic_destiny_write_progress(fl,&EPIC_DESTINY(ch))) goto restore_character;
  if (GET_NAME(ch))
    BUFFER_WRITE("Name: %s\n", GET_NAME(ch));
  if (GET_PASSWD(ch))
    BUFFER_WRITE("Pass: %s\n", GET_PASSWD(ch));

  if (ch->desc && ch->desc->account && ch->desc->account->name)
  {
    BUFFER_WRITE("Acct: %s\n", ch->desc->account->name);
    //    BUFFER_WRITE( "ActN: %s\n", ch->desc->account->name);
  }

  if (GET_TITLE(ch))
    BUFFER_WRITE("Titl: %s\n", GET_TITLE(ch));
  /* Retain a staff member's chosen title across demotion and later promotion. */
  if (GET_IMM_TITLE(ch))
    BUFFER_WRITE("ITtl: %s\n", GET_IMM_TITLE(ch));

  /*save todo lists*/
  struct txt_block *tmp;
  if ((tmp = GET_TODO(ch)))
  {
    BUFFER_WRITE("Todo:\n");
    while (tmp)
    {
      if (tmp->text)
        BUFFER_WRITE("%s\n", tmp->text);
      tmp = tmp->next;
    }
    BUFFER_WRITE("~\n");
  }

  /* Optimize string field writes */
  if (!player_write_string_field(fl, "Desc", ch->player.description)) goto restore_character;
  if (!player_write_string_field(fl, "BGrd", ch->player.background)) goto restore_character;
  if (!player_write_string_field(fl, "Goal", ch->player.goals)) goto restore_character;
  if (!player_write_string_field(fl, "Pers", ch->player.personality)) goto restore_character;
  if (!player_write_string_field(fl, "Idel", ch->player.ideals)) goto restore_character;
  if (!player_write_string_field(fl, "Bond", ch->player.bonds)) goto restore_character;
  if (!player_write_string_field(fl, "Flaw", ch->player.flaws)) goto restore_character;
  /* Persist only live stealth-blocker outcomes; expiry uses real wall time. */
  {
    struct blocker_stealth_check *check;
    prune_blocker_stealth_checks(ch, time(NULL));
    for (check = ch->player_specials->blocker_stealth_checks; check; check = check->next)
      BUFFER_WRITE("BStl: %lld %lld %d\n", (long long)check->guard_vnum,
                   (long long)check->expires, check->passed ? 1 : 0);
  }
  if (BLASTING(ch))
    BUFFER_WRITE("Blst: 1\n");
  if (POOFIN(ch))
    BUFFER_WRITE("PfIn: %s\n", POOFIN(ch));
  if (POOFOUT(ch))
    BUFFER_WRITE("PfOt: %s\n", POOFOUT(ch));
  if (GET_SEX(ch) != PFDEF_SEX)
    BUFFER_WRITE("Sex : %d\n", GET_SEX(ch));
  if (GET_BLOODLINE_SUBTYPE(ch) != PFDEF_SORC_BLOODLINE_SUBTYPE)
    BUFFER_WRITE("SBld: %d\n", GET_BLOODLINE_SUBTYPE(ch));
  if (GET_CLASS(ch) != PFDEF_CLASS)
    BUFFER_WRITE("Clas: %d\n", GET_CLASS(ch));
  if (GET_REAL_RACE(ch) != PFDEF_RACE)
    BUFFER_WRITE("Race: %d\n", GET_REAL_RACE(ch));
  if (GET_REAL_SIZE(ch) != PFDEF_SIZE)
    BUFFER_WRITE("Size: %d\n", GET_REAL_SIZE(ch));
  if (HAS_SET_STATS_STUDY(ch) != PFDEF_HAS_SET_STATS_STUDY)
    BUFFER_WRITE("SySt: %d\n", HAS_SET_STATS_STUDY(ch));
  if (GET_LEVEL(ch) != PFDEF_LEVEL)
    BUFFER_WRITE("Levl: %d\n", GET_LEVEL(ch));
  if (!ch->destiny_form && GET_DISGUISE_RACE(ch))
    BUFFER_WRITE("DRac: %d\n", GET_DISGUISE_RACE(ch));
  if (!ch->destiny_form && GET_DISGUISE_STR(ch))
    BUFFER_WRITE("DStr: %d\n", GET_DISGUISE_STR(ch));
  if (!ch->destiny_form && GET_DISGUISE_DEX(ch))
    BUFFER_WRITE("DDex: %d\n", GET_DISGUISE_DEX(ch));
  if (!ch->destiny_form && GET_DISGUISE_CON(ch))
    BUFFER_WRITE("DCon: %d\n", GET_DISGUISE_CON(ch));
  if (!ch->destiny_form && GET_DISGUISE_AC(ch))
    BUFFER_WRITE("DAC: %d\n", GET_DISGUISE_AC(ch));
  if (NEW_ARCANA_SLOT(ch, 0))
    BUFFER_WRITE("NAr0: %d\n", NEW_ARCANA_SLOT(ch, 0));
  if (NEW_ARCANA_SLOT(ch, 1))
    BUFFER_WRITE("NAr1: %d\n", NEW_ARCANA_SLOT(ch, 1));
  if (NEW_ARCANA_SLOT(ch, 2))
    BUFFER_WRITE("NAr2: %d\n", NEW_ARCANA_SLOT(ch, 2));
  if (NEW_ARCANA_SLOT(ch, 3))
    BUFFER_WRITE("NAr3: %d\n", NEW_ARCANA_SLOT(ch, 3));
  if (NECROMANCER_CAST_TYPE(ch))
    BUFFER_WRITE("NecC: %d\n", NECROMANCER_CAST_TYPE(ch));
  capture_login_room(ch);
  housing_capture_location(ch);
  if (*ch->player_specials->clan_objective_pending[0])
    BUFFER_WRITE("ClGQ: %s\n",ch->player_specials->clan_objective_pending[0]);
  if (*ch->player_specials->clan_objective_pending[1])
    BUFFER_WRITE("ClBQ: %s\n",ch->player_specials->clan_objective_pending[1]);
  if (*ch->player_specials->clan_qm_lock)
    BUFFER_WRITE("ClQM: %s %d\n", ch->player_specials->clan_qm_lock, ch->player_specials->clan_qm_paid);
  if (*ch->player_specials->clan_delivery_lock)
    BUFFER_WRITE("ClDv: %s %d\n",ch->player_specials->clan_delivery_lock,ch->player_specials->clan_delivery_stage);
  if (*ch->player_specials->legendary_operation)
    BUFFER_WRITE("LgTx: %s\n", ch->player_specials->legendary_operation);
  BUFFER_WRITE("Hous: %ld\nHrom: %ld\nECrd: %llu\nEDbt: %llu\n", ch->player_specials->housing_house_id,
               ch->player_specials->housing_room_id, ch->player_specials->estate_credit_receipt, ch->player_specials->estate_debit_receipt);
  BUFFER_WRITE("Id  : %ld\n", GET_IDNUM(ch));
  BUFFER_WRITE("Brth: %ld\n", (long)ch->player.time.birth);
  BUFFER_WRITE("Plyd: %d\n", ch->player.time.played);
  BUFFER_WRITE("Last: %ld\n", (long)ch->player.time.logon);
  BUFFER_WRITE("LstR: %d\n", GET_LAST_ROOM(ch));

  if (GET_LAST_MOTD(ch) != PFDEF_LASTMOTD)
    BUFFER_WRITE("Lmot: %d\n", (int)GET_LAST_MOTD(ch));
  if (GET_LAST_NEWS(ch) != PFDEF_LASTNEWS)
    BUFFER_WRITE("Lnew: %d\n", (int)GET_LAST_NEWS(ch));

  BUFFER_WRITE("DrgB: %d\n", GET_DRAGONBORN_ANCESTRY(ch));

  BUFFER_WRITE("Spek: %d\n", SPEAKING(ch));
  BUFFER_WRITE("Home: %d\n", GET_REGION(ch));
  BUFFER_WRITE("HomT: %d\n", GET_HOMETOWN(ch));
  BUFFER_WRITE("DAd1: %d\n", GET_PC_ADJECTIVE_1(ch));
  BUFFER_WRITE("DAd2: %d\n", GET_PC_ADJECTIVE_2(ch));
  BUFFER_WRITE("DDs1: %d\n", GET_PC_DESCRIPTOR_1(ch));
  BUFFER_WRITE("DDs2: %d\n", GET_PC_DESCRIPTOR_2(ch));

  if (ch->player_specials->saved.new_race_stats)
    BUFFER_WRITE("RacR: %d\n", ch->player_specials->saved.new_race_stats);

  if (GET_HOST(ch))
    BUFFER_WRITE("Host: %s\n", GET_HOST(ch));
  // save arcane mark no matter what
  BUFFER_WRITE("AMrk: %s\n", GET_ARCANE_MARK(ch));
  if (GET_HEIGHT(ch) != PFDEF_HEIGHT)
    BUFFER_WRITE("Hite: %d\n", GET_HEIGHT(ch));
  if (HIGH_ELF_CANTRIP(ch))
    BUFFER_WRITE("HECn: %d\n", HIGH_ELF_CANTRIP(ch));
  if (GET_HOLY_WEAPON_TYPE(ch) != PFDEF_HOLY_WEAPON_TYPE)
    BUFFER_WRITE("HlyW: %d\n", GET_HOLY_WEAPON_TYPE(ch));
  if (GET_WEIGHT(ch) != PFDEF_WEIGHT)
    BUFFER_WRITE("Wate: %d\n", GET_WEIGHT(ch));
  if (GET_ALIGNMENT(ch) != PFDEF_ALIGNMENT)
    BUFFER_WRITE("Alin: %d\n", GET_ALIGNMENT(ch));
  if (GET_CH_AGE(ch) != 0)
    BUFFER_WRITE("Age : %d\n", GET_CH_AGE(ch));
  if ((ch)->player_specials->saved.character_age_saved != 0)
    BUFFER_WRITE("AgeS: %d\n", (ch)->player_specials->saved.character_age_saved);
  if (GET_TEMPLATE(ch) != PFDEF_TEMPLATE)
    BUFFER_WRITE("Tmpl: %d\n", GET_TEMPLATE(ch));
  // Faction mission system
  BUFFER_WRITE("MiCu: %d\n", GET_CURRENT_MISSION(ch));
  BUFFER_WRITE("MiCr: %ld\n", GET_MISSION_CREDITS(ch));
  BUFFER_WRITE("MiCd: %d\n", GET_MISSION_COOLDOWN(ch));
  BUFFER_WRITE("MiSt: %ld\n", GET_MISSION_STANDING(ch));
  BUFFER_WRITE("MiFa: %d\n", GET_MISSION_FACTION(ch));
  BUFFER_WRITE("MiRe: %ld\n", GET_MISSION_REP(ch));
  BUFFER_WRITE("MiXp: %ld\n", GET_MISSION_EXP(ch));
  BUFFER_WRITE("MiDf: %d\n", GET_MISSION_DIFFICULTY(ch));
  BUFFER_WRITE("MiRN: %d\n", GET_MISSION_NPC_NAME_NUM(ch));
  BUFFER_WRITE("MiRm: %d\n", GET_CURRENT_MISSION_ROOM(ch));

  if (GET_QUIT_SURVEY_DONE(ch))
    BUFFER_WRITE("QSvy: %d\n", GET_QUIT_SURVEY_DONE(ch));

  if (VITAL_STRIKING(ch))
    BUFFER_WRITE("VitS: %d\n", VITAL_STRIKING(ch));

  sprintascii(bits, PLR_FLAGS(ch)[0]);
  sprintascii(bits2, PLR_FLAGS(ch)[1]);
  sprintascii(bits3, PLR_FLAGS(ch)[2]);
  sprintascii(bits4, PLR_FLAGS(ch)[3]);
  BUFFER_WRITE("Act : %s %s %s %s\n", bits, bits2, bits3, bits4);

  if(ch->destiny_form) REMOVE_BIT_AR(AFF_FLAGS(ch),AFF_WILD_SHAPE);
  sprintascii(bits, AFF_FLAGS(ch)[0]);
  sprintascii(bits2, AFF_FLAGS(ch)[1]);
  sprintascii(bits3, AFF_FLAGS(ch)[2]);
  sprintascii(bits4, AFF_FLAGS(ch)[3]);
  if(ch->destiny_form) SET_BIT_AR(AFF_FLAGS(ch),AFF_WILD_SHAPE);
  BUFFER_WRITE("Aff : %s %s %s %s\n", bits, bits2, bits3, bits4);

  sprintascii(bits, PRF_FLAGS(ch)[0]);
  sprintascii(bits2, PRF_FLAGS(ch)[1]);
  sprintascii(bits3, PRF_FLAGS(ch)[2]);
  sprintascii(bits4, PRF_FLAGS(ch)[3]);
  BUFFER_WRITE("Pref: %s %s %s %s\n", bits, bits2, bits3, bits4);

  if (GET_SAVE(ch, 0) != PFDEF_SAVETHROW)
    BUFFER_WRITE("Thr1: %d\n", GET_SAVE(ch, 0));
  if (GET_SAVE(ch, 1) != PFDEF_SAVETHROW)
    BUFFER_WRITE("Thr2: %d\n", GET_SAVE(ch, 1));
  if (GET_SAVE(ch, 2) != PFDEF_SAVETHROW)
    BUFFER_WRITE("Thr3: %d\n", GET_SAVE(ch, 2));
  if (GET_SAVE(ch, 3) != PFDEF_SAVETHROW)
    BUFFER_WRITE("Thr4: %d\n", GET_SAVE(ch, 3));
  if (GET_SAVE(ch, 4) != PFDEF_SAVETHROW)
    BUFFER_WRITE("Thr5: %d\n", GET_SAVE(ch, 4));

  if (GET_RESISTANCES(ch, 1) != PFDEF_RESISTANCES)
    BUFFER_WRITE("Res1: %d\n", GET_RESISTANCES(ch, 1));
  if (GET_RESISTANCES(ch, 2) != PFDEF_RESISTANCES)
    BUFFER_WRITE("Res2: %d\n", GET_RESISTANCES(ch, 2));
  if (GET_RESISTANCES(ch, 3) != PFDEF_RESISTANCES)
    BUFFER_WRITE("Res3: %d\n", GET_RESISTANCES(ch, 3));
  if (GET_RESISTANCES(ch, 4) != PFDEF_RESISTANCES)
    BUFFER_WRITE("Res4: %d\n", GET_RESISTANCES(ch, 4));
  if (GET_RESISTANCES(ch, 5) != PFDEF_RESISTANCES)
    BUFFER_WRITE("Res5: %d\n", GET_RESISTANCES(ch, 5));
  if (GET_RESISTANCES(ch, 6) != PFDEF_RESISTANCES)
    BUFFER_WRITE("Res6: %d\n", GET_RESISTANCES(ch, 6));
  if (GET_RESISTANCES(ch, 7) != PFDEF_RESISTANCES)
    BUFFER_WRITE("Res7: %d\n", GET_RESISTANCES(ch, 7));
  if (GET_RESISTANCES(ch, 8) != PFDEF_RESISTANCES)
    BUFFER_WRITE("Res8: %d\n", GET_RESISTANCES(ch, 8));
  if (GET_RESISTANCES(ch, 9) != PFDEF_RESISTANCES)
    BUFFER_WRITE("Res9: %d\n", GET_RESISTANCES(ch, 9));
  if (GET_RESISTANCES(ch, 10) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResA: %d\n", GET_RESISTANCES(ch, 10));
  if (GET_RESISTANCES(ch, 11) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResB: %d\n", GET_RESISTANCES(ch, 11));
  if (GET_RESISTANCES(ch, 12) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResC: %d\n", GET_RESISTANCES(ch, 12));
  if (GET_RESISTANCES(ch, 13) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResD: %d\n", GET_RESISTANCES(ch, 13));
  if (GET_RESISTANCES(ch, 14) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResE: %d\n", GET_RESISTANCES(ch, 14));
  if (GET_RESISTANCES(ch, 15) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResF: %d\n", GET_RESISTANCES(ch, 15));
  if (GET_RESISTANCES(ch, 16) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResG: %d\n", GET_RESISTANCES(ch, 16));
  if (GET_RESISTANCES(ch, 17) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResH: %d\n", GET_RESISTANCES(ch, 17));
  if (GET_RESISTANCES(ch, 18) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResI: %d\n", GET_RESISTANCES(ch, 18));
  if (GET_RESISTANCES(ch, 19) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResJ: %d\n", GET_RESISTANCES(ch, 19));
  if (GET_RESISTANCES(ch, 20) != PFDEF_RESISTANCES)
    BUFFER_WRITE("ResK: %d\n", GET_RESISTANCES(ch, 20));

  if (GET_WIMP_LEV(ch) != PFDEF_WIMPLEV)
    BUFFER_WRITE("Wimp: %d\n", GET_WIMP_LEV(ch));
  if (GET_FREEZE_LEV(ch) != PFDEF_FREEZELEV)
    BUFFER_WRITE("Frez: %d\n", GET_FREEZE_LEV(ch));
  if (GET_INVIS_LEV(ch) != PFDEF_INVISLEV)
    BUFFER_WRITE("Invs: %d\n", GET_INVIS_LEV(ch));
  if (GET_LOADROOM(ch) != PFDEF_LOADROOM)
    BUFFER_WRITE("Room: %d\n", GET_LOADROOM(ch));
  if (ch->player_specials->saved.active_fiendish_boons != 0)
    BUFFER_WRITE("FdBn: %d\n", ch->player_specials->saved.active_fiendish_boons);
  if (ch->player_specials->saved.channel_energy_type != 0)
    BUFFER_WRITE("ChEn: %d\n", ch->player_specials->saved.channel_energy_type);

  if (FIXED_BAB(ch) != 0)
    BUFFER_WRITE("FBAB: %d\n", FIXED_BAB(ch));

  BUFFER_WRITE("FaAd: %ld\n", GET_FACTION_STANDING(ch, FACTION_ADVENTURERS));

  if (GET_BAD_PWS(ch) != PFDEF_BADPWS)
    BUFFER_WRITE("Badp: %d\n", GET_BAD_PWS(ch));
  if (GET_BACKGROUND(ch) != 0)
    BUFFER_WRITE("BGnd: %d\n", GET_BACKGROUND(ch));
  if (GET_PRACTICES(ch) != PFDEF_PRACTICES)
    BUFFER_WRITE("Lern: %d\n", GET_PRACTICES(ch));
  if (GET_TRAINS(ch) != PFDEF_TRAINS)
    BUFFER_WRITE("Trns: %d\n", GET_TRAINS(ch));
  if (GET_BOOSTS(ch) != PFDEF_BOOSTS)
    BUFFER_WRITE("Bost: %d\n", GET_BOOSTS(ch));
  if (ch->player_specials->saved.legacy_undead_boost_version)
    BUFFER_WRITE("Bmgv: %d\n", ch->player_specials->saved.legacy_undead_boost_version);

  if (GET_1ST_DOMAIN(ch) != PFDEF_DOMAIN_1)
    BUFFER_WRITE("Dom1: %d\n", GET_1ST_DOMAIN(ch));
  if (GET_2ND_DOMAIN(ch) != PFDEF_DOMAIN_2)
    BUFFER_WRITE("Dom2: %d\n", GET_2ND_DOMAIN(ch));
  if (GET_SPECIALTY_SCHOOL(ch) != PFDEF_SPECIALTY_SCHOOL)
    BUFFER_WRITE("SSch: %d\n", GET_SPECIALTY_SCHOOL(ch));
  if (GET_1ST_RESTRICTED_SCHOOL(ch) != PFDEF_RESTRICTED_SCHOOL_1)
    BUFFER_WRITE("RSc1: %d\n", GET_1ST_RESTRICTED_SCHOOL(ch));
  if (GET_2ND_RESTRICTED_SCHOOL(ch) != PFDEF_RESTRICTED_SCHOOL_2)
    BUFFER_WRITE("RSc2: %d\n", GET_2ND_RESTRICTED_SCHOOL(ch));

  if (GET_PREFERRED_ARCANE(ch) != PFDEF_PREFERRED_ARCANE)
    BUFFER_WRITE("PCAr: %d\n", GET_PREFERRED_ARCANE(ch));
  if (GET_PREFERRED_MARTIAL(ch) != PFDEF_PREFERRED_MARTIAL)
    BUFFER_WRITE("PCMa: %d\n", GET_PREFERRED_MARTIAL(ch));
  if (GET_PREFERRED_DIVINE(ch) != PFDEF_PREFERRED_DIVINE)
    BUFFER_WRITE("PCDi: %d\n", GET_PREFERRED_DIVINE(ch));

  if (GET_FEAT_POINTS(ch) != 0)
    BUFFER_WRITE("Ftpt: %d\n", GET_FEAT_POINTS(ch));

  if (GET_TALENT_POINTS(ch) != 0)
    BUFFER_WRITE("Tlpt: %d\n", GET_TALENT_POINTS(ch));
  /* Save rank array (fixed TALENT_MAX entries) */
  BUFFER_WRITE("Tlrk:");
  for (i = 0; i < TALENT_MAX; i++)
    BUFFER_WRITE(" %d", ch->player_specials->saved.talent_ranks[i]);
  BUFFER_WRITE("\n");
  /* Also write a zeroed legacy bitset for compatibility, or synthesize from ranks */
  unsigned int b1 = 0, b2 = 0;
  for (i = 1; i < 64; i++)
    if (ch->player_specials->saved.talent_ranks[i] > 0)
    {
      if (i < 32)
        b1 |= (1U << (i % 32));
      else
        b2 |= (1U << (i % 32));
    }
  BUFFER_WRITE("Tlbt: %u %u\n", b1, b2);

  BUFFER_WRITE("Cfpt:\n");
  for (i = 0; i < NUM_CLASSES; i++)
    if (GET_CLASS_FEATS(ch, i) != 0)
      BUFFER_WRITE("%d %d\n", i, GET_CLASS_FEATS(ch, i));
  BUFFER_WRITE("0\n");

  BUFFER_WRITE("Dfsp: %d\n",ch->player_specials->saved.destiny_feats_spent);
  BUFFER_WRITE("Dfra: %lld\n",(long long)ch->player_specials->saved.destiny_respec_ack);
  BUFFER_WRITE("Dasq: %lld\n",(long long)ch->player_specials->saved.destiny_archmage_slot_ack);
  BUFFER_WRITE("Dasc: %d\n",ch->player_specials->saved.destiny_archmage_slot_class);
  BUFFER_WRITE("Dasm: %d\n",ch->player_specials->saved.destiny_archmage_slot_mask);
  for (i=0;i<DESTINY_FEAT_PICKS;++i) {
    const struct epic_destiny_feat_pick *pick=&ch->player_specials->saved.destiny_feat_picks[i];
    if (pick->feat) BUFFER_WRITE("Dfpk: %d %d %d %d %d %d\n",i,pick->feat,pick->rank,pick->kind,pick->detail,pick->detail2);
  }
  if (GET_EPIC_FEAT_POINTS(ch) != 0)
    BUFFER_WRITE("Efpt: %d\n", GET_EPIC_FEAT_POINTS(ch));

  BUFFER_WRITE("Ecfp:\n");
  for (i = 0; i < NUM_CLASSES; i++)
    if (GET_EPIC_CLASS_FEATS(ch, i) != 0)
      BUFFER_WRITE("%d %d\n", i, GET_EPIC_CLASS_FEATS(ch, i));
  BUFFER_WRITE("0\n");

  if (GET_COND(ch, HUNGER) != PFDEF_HUNGER && GET_LEVEL(ch) < LVL_IMMORT)
    BUFFER_WRITE("Hung: %d\n", GET_COND(ch, HUNGER));
  if (GET_COND(ch, THIRST) != PFDEF_THIRST && GET_LEVEL(ch) < LVL_IMMORT)
    BUFFER_WRITE("Thir: %d\n", GET_COND(ch, THIRST));
  if (GET_COND(ch, DRUNK) != PFDEF_DRUNK && GET_LEVEL(ch) < LVL_IMMORT)
    BUFFER_WRITE("Drnk: %d\n", GET_COND(ch, DRUNK));

  if (GET_HIT(ch) != PFDEF_HIT || GET_MAX_HIT(ch) != PFDEF_MAXHIT)
    BUFFER_WRITE("Hit : %d/%d\n", legendary_saved_hp, GET_MAX_HIT(ch));
  if (GET_PSP(ch) != PFDEF_PSP || GET_MAX_PSP(ch) != PFDEF_MAXPSP)
    BUFFER_WRITE("PSP : %d/%d\n", legendary_saved_psp, GET_MAX_PSP(ch));
  if (GET_MOVE(ch) != PFDEF_MOVE || GET_MAX_MOVE(ch) != PFDEF_MAXMOVE)
    BUFFER_WRITE("Move: %d/%d\n", legendary_saved_move, GET_MAX_MOVE(ch));

  if (GET_HP_REGEN(ch) != PFDEF_HP_REGEN)
    BUFFER_WRITE("HPRg : %d\n", GET_HP_REGEN(ch));
  if (GET_MV_REGEN(ch) != PFDEF_MV_REGEN)
    BUFFER_WRITE("MVRg : %d\n", GET_MV_REGEN(ch));
  if (GET_PSP_REGEN(ch) != PFDEF_PSP_REGEN)
    BUFFER_WRITE("PSRg : %d\n", GET_PSP_REGEN(ch));

  /* Moon bonus spells */
  if (ch->player_specials->saved.moon_bonus_spells != 0)
    BUFFER_WRITE("MBSp: %d\n", ch->player_specials->saved.moon_bonus_spells);
  if (ch->player_specials->saved.moon_bonus_spells_used != 0)
    BUFFER_WRITE("MBSU: %d\n", ch->player_specials->saved.moon_bonus_spells_used);
  if (ch->player_specials->saved.moon_bonus_regen_timer != 0)
    BUFFER_WRITE("MBSR: %d\n", ch->player_specials->saved.moon_bonus_regen_timer);

  if (GET_SETCLOAK_TIMER(ch) != PFDEF_SETCLOAK_TIMER)
    BUFFER_WRITE("ClkT : %d\n", GET_SETCLOAK_TIMER(ch));

  if (GET_PVP_TIMER(ch) != 0)
    BUFFER_WRITE("PvPT: %ld\n", GET_PVP_TIMER(ch));

  if (ch->player_specials->saved.last_device_recharge != 0)
    BUFFER_WRITE("DvRc: %ld\n", ch->player_specials->saved.last_device_recharge);

  if (GET_STR(ch) != PFDEF_STR || GET_ADD(ch) != PFDEF_STRADD)
    BUFFER_WRITE("Str : %d/%d\n", GET_STR(ch), GET_ADD(ch));

  if (GET_INT(ch) != PFDEF_INT)
    BUFFER_WRITE("Int : %d\n", GET_INT(ch));
  if (GET_WIS(ch) != PFDEF_WIS)
    BUFFER_WRITE("Wis : %d\n", GET_WIS(ch));
  if (GET_DEX(ch) != PFDEF_DEX)
    BUFFER_WRITE("Dex : %d\n", GET_DEX(ch));
  if (GET_CON(ch) != PFDEF_CON)
    BUFFER_WRITE("Con : %d\n", GET_CON(ch));
  if (GET_CHA(ch) != PFDEF_CHA)
    BUFFER_WRITE("Cha : %d\n", GET_CHA(ch));

  if (GET_AC(ch) != PFDEF_AC)
    BUFFER_WRITE("Ac  : %d\n", GET_AC(ch));
  if (GET_GOLD(ch) != PFDEF_GOLD)
    BUFFER_WRITE("Gold: %d\n", GET_GOLD(ch));
  if (GET_BANK_GOLD(ch) != PFDEF_BANK)
    BUFFER_WRITE("Bank: %d\n", GET_BANK_GOLD(ch));
  if (GET_EXP(ch) != PFDEF_EXP)
    BUFFER_WRITE("Exp : %ld\n", GET_EXP(ch));
  if (GET_ARTISAN_EXP(ch) != 0)
    BUFFER_WRITE("AExp: %d\n", GET_ARTISAN_EXP(ch));
  if (GET_HITROLL(ch) != PFDEF_HITROLL)
    BUFFER_WRITE("Hrol: %d\n", GET_HITROLL(ch));
  if (GET_DAMROLL(ch) != PFDEF_DAMROLL)
    BUFFER_WRITE("Drol: %d\n", GET_DAMROLL(ch));
  if (GET_SPELL_RES(ch) != PFDEF_SPELL_RES)
    BUFFER_WRITE("SpRs: %d\n", GET_SPELL_RES(ch));
  if (!ch->destiny_form && IS_MORPHED(ch) != PFDEF_MORPHED)
    BUFFER_WRITE("Mrph: %d\n", IS_MORPHED(ch));
  if (MERGE_FORMS_TIMER(ch) != 0)
    BUFFER_WRITE("MFrm: %d\n", MERGE_FORMS_TIMER(ch));
  if (GET_EIDOLON_BASE_FORM(ch) != 0)
    BUFFER_WRITE("EidB: %d\n", GET_EIDOLON_BASE_FORM(ch));
  if (CALL_EIDOLON_COOLDOWN(ch) != 0)
    BUFFER_WRITE("EidC: %d\n", CALL_EIDOLON_COOLDOWN(ch));
  if (GET_FORAGE_COOLDOWN(ch) != 0)
    BUFFER_WRITE("FrgC: %d\n", GET_FORAGE_COOLDOWN(ch));
  if (GET_SCROUNGE_COOLDOWN(ch) != 0)
    BUFFER_WRITE("Scrg: %d\n", GET_SCROUNGE_COOLDOWN(ch));
  if (GET_SPIRITUAL_WEAPON_COOLDOWN(ch) != 0)
    BUFFER_WRITE("SpWC: %d\n", GET_SPIRITUAL_WEAPON_COOLDOWN(ch));
  if (GET_IRRESISTIBLE_MAGIC_COOLDOWN(ch) != 0)
    BUFFER_WRITE("IrMC: %d\n", GET_IRRESISTIBLE_MAGIC_COOLDOWN(ch));
  if (GET_QUICK_CAST_COOLDOWN(ch) != 0)
    BUFFER_WRITE("QkCs: %d\n", GET_QUICK_CAST_COOLDOWN(ch));
  if (GET_SPELL_RECALL_COOLDOWN(ch) != 0)
    BUFFER_WRITE("SpRc: %d\n", GET_SPELL_RECALL_COOLDOWN(ch));
  if (GET_COSMIC_AWARENESS_COOLDOWN(ch) != 0)
    BUFFER_WRITE("CoAw: %d\n", GET_COSMIC_AWARENESS_COOLDOWN(ch));
  if (get_epic_spell_casts_max(ch) > 0 || GET_EPIC_SPELL_CASTS(ch) >= 0)
  {
    int epic_spell_casts_max = get_epic_spell_casts_max(ch);
    normalize_epic_spell_casts(ch);
    if (GET_EPIC_SPELL_CASTS(ch) != epic_spell_casts_max ||
        GET_EPIC_SPELL_REGEN_TIMER(ch) != 0)
      BUFFER_WRITE("EpCs: %d\n", GET_EPIC_SPELL_CASTS(ch));
    if (GET_EPIC_SPELL_REGEN_TIMER(ch) != 0)
      BUFFER_WRITE("EpRg: %d\n", GET_EPIC_SPELL_REGEN_TIMER(ch));
  }
  normalize_epic_preparation_casts(ch);
  if (GET_EPIC_PREPARATION_CASTS(ch) != epic_preparation_casts_max(ch))
    BUFFER_WRITE("EpPc: %d\n", GET_EPIC_PREPARATION_CASTS(ch));
  if (GET_EPIC_PREPARATION_REGEN_TIMER(ch) != 0)
    BUFFER_WRITE("EpPr: %d\n", GET_EPIC_PREPARATION_REGEN_TIMER(ch));
  if (GET_RETAINER_COOLDOWN(ch) != 0)
    BUFFER_WRITE("RetC: %d\n", GET_RETAINER_COOLDOWN(ch));
  if (GET_BONUS_DOMAIN_SLOTS_USED(ch) != 0)
    BUFFER_WRITE("BDsU: %d\n", GET_BONUS_DOMAIN_SLOTS_USED(ch));
  if (GET_BONUS_DOMAIN_REGEN_TIMER(ch) != 0)
    BUFFER_WRITE("BDsT: %d\n", GET_BONUS_DOMAIN_REGEN_TIMER(ch));
  if (GET_BONUS_SLOTS_USED(ch) != 0)
    BUFFER_WRITE("BSlU: %d\n", GET_BONUS_SLOTS_USED(ch));
  if (GET_BONUS_SLOTS_REGEN_TIMER(ch) != 0)
    BUFFER_WRITE("BSlT: %d\n", GET_BONUS_SLOTS_REGEN_TIMER(ch));
  if (GET_WARLOCK_BOOK_SPELL(ch, 0) != 0)
    BUFFER_WRITE("BoS1: %d\n", GET_WARLOCK_BOOK_SPELL(ch, 0));
  if (GET_WARLOCK_BOOK_SPELL(ch, 1) != 0)
    BUFFER_WRITE("BoS2: %d\n", GET_WARLOCK_BOOK_SPELL(ch, 1));
  if (GET_WARLOCK_BOOK_COOLDOWN(ch, 0) != 0)
    BUFFER_WRITE("BoC1: %d\n", GET_WARLOCK_BOOK_COOLDOWN(ch, 0));
  if (GET_WARLOCK_BOOK_COOLDOWN(ch, 1) != 0)
    BUFFER_WRITE("BoC2: %d\n", GET_WARLOCK_BOOK_COOLDOWN(ch, 1));
  if (GET_WARLOCK_WHISPERS_COOLDOWN(ch) != 0)
    BUFFER_WRITE("WhCd: %d\n", GET_WARLOCK_WHISPERS_COOLDOWN(ch));
  if (GET_WARLOCK_CHAINS_COOLDOWN(ch) != 0)
    BUFFER_WRITE("WcCd: %d\n", GET_WARLOCK_CHAINS_COOLDOWN(ch));
  if (GET_WARLOCK_VISIONS_COOLDOWN(ch) != 0)
    BUFFER_WRITE("WvCd: %d\n", GET_WARLOCK_VISIONS_COOLDOWN(ch));
  if (GET_WARLOCK_WITCH_CONCENTRATION_COOLDOWN(ch) != 0)
    BUFFER_WRITE("WwCd: %d\n", GET_WARLOCK_WITCH_CONCENTRATION_COOLDOWN(ch));
  BUFFER_WRITE("God : %d\n", GET_DEITY(ch));
  BUFFER_WRITE("RsPn: %d\n", ch->player_specials->restring_pending ? 1 : 0);
  BUFFER_WRITE("RlCd: %lld %lld %d\n",
               (long long)ch->player_specials->saved.religion_devote_after,
               (long long)ch->player_specials->saved.religion_hospitality_after,
               ch->player_specials->saved.religion_channel_off ? 1 : 0);
  for (i = 1; i < RELIGION_DEITY_CAPACITY; ++i)
    if (ch->player_specials->saved.religion_standing[i] > 0 &&
        ch->player_specials->saved.religion_standing[i] <= 336)
      BUFFER_WRITE("RlSt: %d %d\n", i, ch->player_specials->saved.religion_standing[i]);
  if (GET_AUTOCQUEST_VNUM(ch) != PFDEF_AUTOCQUEST_VNUM)
    BUFFER_WRITE("Cvnm: %d\n", GET_AUTOCQUEST_VNUM(ch));
  if (GET_AUTOCQUEST_MAKENUM(ch) != PFDEF_AUTOCQUEST_MAKENUM)
    BUFFER_WRITE("Cmnm: %d\n", GET_AUTOCQUEST_MAKENUM(ch));
  if (GET_AUTOCQUEST_QP(ch) != PFDEF_AUTOCQUEST_QP)
    BUFFER_WRITE("Cqps: %d\n", GET_AUTOCQUEST_QP(ch));
  if (GET_AUTOCQUEST_EXP(ch) != PFDEF_AUTOCQUEST_EXP)
    BUFFER_WRITE("Cexp: %d\n", GET_AUTOCQUEST_EXP(ch));
  if (GET_AUTOCQUEST_GOLD(ch) != PFDEF_AUTOCQUEST_GOLD)
    BUFFER_WRITE("Cgld: %d\n", GET_AUTOCQUEST_GOLD(ch));
  if (GET_AUTOCQUEST_DESC(ch) != PFDEF_AUTOCQUEST_DESC)
    BUFFER_WRITE("Cdsc: %s\n", GET_AUTOCQUEST_DESC(ch));
  if (GET_AUTOCQUEST_MATERIAL(ch) != PFDEF_AUTOCQUEST_MATERIAL)
    BUFFER_WRITE("Cmat: %d\n", GET_AUTOCQUEST_MATERIAL(ch));

  if (EFREETI_MAGIC_USES(ch) != PFDEF_EFREETI_MAGIC_USES)
    BUFFER_WRITE("EfMU: %d\n", EFREETI_MAGIC_USES(ch));
  if (EFREETI_MAGIC_TIMER(ch) != PFDEF_EFREETI_MAGIC_TIMER)
    BUFFER_WRITE("EfMT: %d\n", EFREETI_MAGIC_TIMER(ch));
  if (GET_ENCUMBRANCE_MOD(ch) != 0)
    BUFFER_WRITE("EncM: %d\n", GET_ENCUMBRANCE_MOD(ch));
  BUFFER_WRITE("EldE: %d\n", GET_ELDRITCH_ESSENCE(ch));
  BUFFER_WRITE("EldS: %d\n", GET_ELDRITCH_SHAPE(ch));
  if (GET_DR_MOD(ch) > 0)
    BUFFER_WRITE("DRMd: %d\n", GET_DR_MOD(ch));

  /* Golem crafting info */
  if (ch->char_specials.saved.golem_appearance > 0)
    BUFFER_WRITE("GolA: %d\n", ch->char_specials.saved.golem_appearance);
  if (ch->char_specials.saved.golem_stored_type != GOLEM_TYPE_NONE)
  {
    BUFFER_WRITE("GolT: %d\n", ch->char_specials.saved.golem_stored_type);
    BUFFER_WRITE("GolS: %d\n", ch->char_specials.saved.golem_stored_size);
    if (ch->char_specials.saved.golem_stored_hp > 0)
      BUFFER_WRITE("GolH: %d\n", ch->char_specials.saved.golem_stored_hp);
  }
  if (ch->char_specials.saved.golem_recall_cooldown != 0)
    BUFFER_WRITE("GolC: %ld\n", ch->char_specials.saved.golem_recall_cooldown);
  if (ch->char_specials.saved.golem_directive != GOLEM_DIRECTIVE_NONE)
    BUFFER_WRITE("GolD: %d\n", ch->char_specials.saved.golem_directive);

  if (DRAGON_MAGIC_USES(ch) != PFDEF_DRAGON_MAGIC_USES)
    BUFFER_WRITE("DrMU: %d\n", DRAGON_MAGIC_USES(ch));
  if (DRAGON_MAGIC_TIMER(ch) != PFDEF_DRAGON_MAGIC_TIMER)
    BUFFER_WRITE("DrMT: %d\n", DRAGON_MAGIC_TIMER(ch));
  if (PIXIE_DUST_USES(ch) != PFDEF_PIXIE_DUST_USES)
    BUFFER_WRITE("PxDU: %d\n", PIXIE_DUST_USES(ch));
  if (PIXIE_DUST_TIMER(ch) != PFDEF_PIXIE_DUST_TIMER)
    BUFFER_WRITE("PxDT: %d\n", PIXIE_DUST_TIMER(ch));

  if (LAUGHING_TOUCH_USES(ch) != PFDEF_LAUGHING_TOUCH_USES)
    BUFFER_WRITE("LTCU: %d\n", LAUGHING_TOUCH_USES(ch));
  if (LAUGHING_TOUCH_TIMER(ch) != PFDEF_LAUGHING_TOUCH_TIMER)
    BUFFER_WRITE("LTCT: %d\n", LAUGHING_TOUCH_TIMER(ch));

  if (FLEETING_GLANCE_USES(ch) != PFDEF_FLEETING_GLANCE_USES)
    BUFFER_WRITE("FLGU: %d\n", FLEETING_GLANCE_USES(ch));
  if (FLEETING_GLANCE_TIMER(ch) != PFDEF_FLEETING_GLANCE_TIMER)
    BUFFER_WRITE("FLGT: %d\n", FLEETING_GLANCE_TIMER(ch));

  if (FEY_SHADOW_WALK_USES(ch) != PFDEF_FEY_SHADOW_WALK_USES)
    BUFFER_WRITE("FSWU: %d\n", FEY_SHADOW_WALK_USES(ch));
  if (FEY_SHADOW_WALK_TIMER(ch) != PFDEF_FEY_SHADOW_WALK_TIMER)
    BUFFER_WRITE("FSWT: %d\n", FEY_SHADOW_WALK_TIMER(ch));

  if (GET_FAST_HEALING_MOD(ch) != 0)
    BUFFER_WRITE("FstH: %d\n", GET_FAST_HEALING_MOD(ch));
  if (GRAVE_TOUCH_USES(ch) != PFDEF_GRAVE_TOUCH_USES)
    BUFFER_WRITE("GTCU: %d\n", GRAVE_TOUCH_USES(ch));
  if (GRAVE_TOUCH_TIMER(ch) != PFDEF_GRAVE_TOUCH_TIMER)
    BUFFER_WRITE("GTCT: %d\n", GRAVE_TOUCH_TIMER(ch));
  if (GET_FIGHT_TO_THE_DEATH_COOLDOWN(ch) != 0)
    BUFFER_WRITE("FttD: %d\n", GET_FIGHT_TO_THE_DEATH_COOLDOWN(ch));
  if (GET_DRAGON_BOND_TYPE(ch) != 0)
    BUFFER_WRITE("DrBT: %d\n", GET_DRAGON_BOND_TYPE(ch));
  if (GET_DRAGON_RIDER_DRAGON_TYPE(ch) != 0)
    BUFFER_WRITE("DrDT: %d\n", GET_DRAGON_RIDER_DRAGON_TYPE(ch));

  if (GRASP_OF_THE_DEAD_USES(ch) != PFDEF_GRASP_OF_THE_DEAD_USES)
    BUFFER_WRITE("GODU: %d\n", GRASP_OF_THE_DEAD_USES(ch));
  if (GRASP_OF_THE_DEAD_TIMER(ch) != PFDEF_GRASP_OF_THE_DEAD_TIMER)
    BUFFER_WRITE("GODT: %d\n", GRASP_OF_THE_DEAD_TIMER(ch));

  if (INCORPOREAL_FORM_USES(ch) != PFDEF_INCORPOREAL_FORM_USES)
    BUFFER_WRITE("InFU: %d\n", INCORPOREAL_FORM_USES(ch));
  if (INCORPOREAL_FORM_TIMER(ch) != PFDEF_INCORPOREAL_FORM_TIMER)
    BUFFER_WRITE("InFT: %d\n", INCORPOREAL_FORM_TIMER(ch));

  if (GET_PSIONIC_ENERGY_TYPE(ch) != PFDEF_PSIONIC_ENERGY_TYPE)
    BUFFER_WRITE("PsET: %d\n", GET_PSIONIC_ENERGY_TYPE(ch));

  if (GET_OLC_ZONE(ch) != PFDEF_OLC)
    BUFFER_WRITE("Olc : %d\n", GET_OLC_ZONE(ch));
  if (GET_PAGE_LENGTH(ch) != PFDEF_PAGELENGTH)
    BUFFER_WRITE("Page: %d\n", GET_PAGE_LENGTH(ch));
  if (GET_SCREEN_WIDTH(ch) != PFDEF_SCREENWIDTH)
    BUFFER_WRITE("ScrW: %d\n", GET_SCREEN_WIDTH(ch));
  if (GET_QUESTPOINTS(ch) != PFDEF_QUESTPOINTS)
    BUFFER_WRITE("Qstp: %d\n", GET_QUESTPOINTS(ch));
  if (GET_QUEST_COUNTER(ch, 0) != PFDEF_QUESTCOUNT)
    BUFFER_WRITE("Qcnt: %d\n", GET_QUEST_COUNTER(ch, 0));
  if (GET_QUEST_COUNTER(ch, 1) != PFDEF_QUESTCOUNT)
    BUFFER_WRITE("Qcn1: %d\n", GET_QUEST_COUNTER(ch, 1));
  if (GET_QUEST_COUNTER(ch, 2) != PFDEF_QUESTCOUNT)
    BUFFER_WRITE("Qcn2: %d\n", GET_QUEST_COUNTER(ch, 2));
  if (GET_NUM_QUESTS(ch) != PFDEF_COMPQUESTS)
  {
    BUFFER_WRITE("Qest:\n");
    for (i = 0; i < GET_NUM_QUESTS(ch); i++)
      BUFFER_WRITE("%d\n", ch->player_specials->saved.completed_quests[i]);
    BUFFER_WRITE("%d\n", NOTHING);
  }

  if (ch->player_specials->saved.disguise_generation)
    BUFFER_WRITE("DgGn: %llu\n", ch->player_specials->saved.disguise_generation);
  if (COSMETIC_DISGUISE(ch).instance)
  {
    struct disguise_appearance *appearance = &COSMETIC_DISGUISE(ch);
    BUFFER_WRITE("DgA2: %llu %d %d %d %d %d %d %d %d\n", appearance->instance, appearance->race,
                 appearance->age, appearance->sex, appearance->roll, appearance->descriptor1,
                 appearance->adjective1, appearance->descriptor2, appearance->adjective2);
  }
  if (IS_IRDA_FORM(ch))
  {
    struct disguise_appearance *form = &IRDA_APPEARANCE(ch);
    BUFFER_WRITE("AiFm: %llu %d %d %d %d %d %d %d\n", form->instance, form->race, form->age, form->sex,
                 form->descriptor1, form->adjective1, form->descriptor2, form->adjective2);
  }
  if (IS_ALTER_SELF(ch))
    BUFFER_WRITE("AlRc: %d\n", ALTER_SELF_RACE(ch));
  {
    struct disguise_observation *entry;
    for (entry = ch->player_specials->saved.disguise_observations; entry; entry = entry->next)
      if (entry->instance)
        BUFFER_WRITE("DgOb: %ld %llu %d\n", entry->subject, entry->instance, entry->detected);
  }

  if (!IS_NPC(ch) && GET_REAL_RACE(ch) == DL_RACE_SIVAK_DRACONIAN)
  {
    struct sivak_form *form;
    for (form = ch->player_specials->saved.sivak_forms; form; form = form->next)
    {
      size_t offset;
      BUFFER_WRITE("SvFm: %llu %ld %d %d %d %d\n", form->id, form->source,
                   form->npc, form->race, form->size, form->sex);
      /* Keep each write below save_char's 2KB temporary buffer. */
      for (offset = 0; offset < strlen(form->short_desc); offset += 500)
        BUFFER_WRITE("%.500s", form->short_desc + offset);
      BUFFER_WRITE("~\n");
      for (offset = 0; offset < strlen(form->description); offset += 500)
        BUFFER_WRITE("%.500s", form->description + offset);
      BUFFER_WRITE("~\n");
    }
    if (IS_SIVAK_FORM(ch))
      BUFFER_WRITE("SvAc: %llu\n", active_sivak_form(ch)->id);
  }

  if (ch->player_specials->saved.irda_augment_ready)
    BUFFER_WRITE("AiAu: %lld\n", (long long)ch->player_specials->saved.irda_augment_ready);
  if (ch->player_specials->saved.irda_mirage_ready[0] ||
      ch->player_specials->saved.irda_mirage_ready[1] ||
      ch->player_specials->saved.irda_mirage_ready[2])
    BUFFER_WRITE("AiMf: %lld %lld %lld\n",
                 (long long)ch->player_specials->saved.irda_mirage_ready[0],
                 (long long)ch->player_specials->saved.irda_mirage_ready[1],
                 (long long)ch->player_specials->saved.irda_mirage_ready[2]);
  if (ch->player_specials->saved.eidolon_training_saved)
    BUFFER_WRITE("EiTr: %d %d %d %d %d %d %d %d\n",
                 ch->player_specials->saved.eidolon_training_rank,
                 ch->player_specials->saved.eidolon_training_experience,
                 ch->player_specials->saved.eidolon_pet_experience,
                 ch->player_specials->saved.eidolon_training_skills[0],
                 ch->player_specials->saved.eidolon_training_skills[1],
                 ch->player_specials->saved.eidolon_training_skills[2],
                 ch->player_specials->saved.eidolon_training_skills[3],
                 ch->player_specials->saved.eidolon_training_skills[4]);
  for (i=1;i<10;i++) {
    struct called_companion_training *record=&ch->player_specials->saved.called_training[i];
    if (record->saved)
      BUFFER_WRITE("CaTr: %d %d %d %d %d %d %d %d %d\n",i,record->rank,record->experience,
          record->pet_experience,
          record->skills[0],record->skills[1],record->skills[2],record->skills[3],record->skills[4]);
  }
  if (ch->player_specials->saved.aurak_magic_refresh)
    BUFFER_WRITE("AuMp: %d %lld\n", ch->player_specials->saved.aurak_magic_spent,
                 (long long)ch->player_specials->saved.aurak_magic_refresh);
  if (ch->player_specials->saved.aurak_dominate_ready)
    BUFFER_WRITE("AuDm: %lld\n", (long long)ch->player_specials->saved.aurak_dominate_ready);
  if (ch->player_specials->saved.aurak_breath_ready)
    BUFFER_WRITE("AuBr: %lld\n", (long long)ch->player_specials->saved.aurak_breath_ready);

  /* Save introduction list */
  {
    int intro_count = 0;
    for (i = 0; i < MAX_INTROS && ch->player_specials->saved.intro_list[i] != NULL; i++)
      intro_count++;

    if (intro_count > 0)
    {
      BUFFER_WRITE("Intr:\n");
      for (i = 0; i < intro_count; i++)
        BUFFER_WRITE("%s\n", ch->player_specials->saved.intro_list[i]);
      BUFFER_WRITE("~\n");
    }
  }

  if (GET_NSUPPLY_COOLDOWN(ch) != 0)
    BUFFER_WRITE("SpCd: %d\n", GET_NSUPPLY_COOLDOWN(ch));
  if (GET_NSUPPLY_NUM_MADE(ch) != 0)
    BUFFER_WRITE("SpNM: %d\n", GET_NSUPPLY_NUM_MADE(ch));

  if (GET_QUEST(ch, RELIGION_QUEST_SLOT) != PFDEF_CURRQUEST) {
    BUFFER_WRITE("Qcu3: %d\n", GET_QUEST(ch, RELIGION_QUEST_SLOT));
    BUFFER_WRITE("Qcn3: %d\n", GET_QUEST_COUNTER(ch, RELIGION_QUEST_SLOT));
    BUFFER_WRITE("Qti3: %d\n", GET_QUEST_TIME(ch, RELIGION_QUEST_SLOT));
  }
  if (GET_QUEST(ch, 0) != PFDEF_CURRQUEST)
    BUFFER_WRITE("Qcur: %d\n", GET_QUEST(ch, 0));
  if (GET_QUEST(ch, 1) != PFDEF_CURRQUEST)
    BUFFER_WRITE("Qcu1: %d\n", GET_QUEST(ch, 1));
  if (GET_QUEST(ch, 2) != PFDEF_CURRQUEST)
    BUFFER_WRITE("Qcu2: %d\n", GET_QUEST(ch, 2));
  if (GET_QUEST_TIME(ch, 0) != 0)
    BUFFER_WRITE("Qtim: %d\n", GET_QUEST_TIME(ch, 0));
  if (GET_QUEST_TIME(ch, 1) != 0)
    BUFFER_WRITE("Qti1: %d\n", GET_QUEST_TIME(ch, 1));
  if (GET_QUEST_TIME(ch, 2) != 0)
    BUFFER_WRITE("Qti2: %d\n", GET_QUEST_TIME(ch, 2));
  if (GET_DIPTIMER(ch) != PFDEF_DIPTIMER)
    BUFFER_WRITE("DipT: %d\n", GET_DIPTIMER(ch));
  if (GET_CLAN(ch) != PFDEF_CLAN)
    BUFFER_WRITE("Cln : %d\n", GET_CLAN(ch));
  {
    struct txt_block *notice;
    for (notice = ch->player_specials->saved.clan_login_notices; notice; notice = notice->next)
      BUFFER_WRITE("CNot: %s\n", notice->text);
  }
  if (ch->player_specials->saved.clan_application_result)
    BUFFER_WRITE("CApp: %d %s\n", ch->player_specials->saved.clan_application_result,
                 ch->player_specials->saved.clan_application_name);
  if (GET_CLANRANK(ch) != PFDEF_CLANRANK)
    BUFFER_WRITE("Clrk: %d\n", GET_CLANRANK(ch));
  if (GET_CLANPOINTS(ch) != PFDEF_CLANPOINTS)
    BUFFER_WRITE("CPts: %d\n", GET_CLANPOINTS(ch));
  if (GET_SLAYER_JUDGEMENT(ch) != 0)
    BUFFER_WRITE("Slyr: %d\n", GET_SLAYER_JUDGEMENT(ch));
  if (GET_BANE_TARGET_TYPE(ch) != 0)
    BUFFER_WRITE("Bane: %d\n", GET_BANE_TARGET_TYPE(ch));
  if (GET_FAVORED_TERRAIN(ch) != -1)
    BUFFER_WRITE("InqT: %d\n", GET_FAVORED_TERRAIN(ch));
  if (GET_FAVORED_TERRAIN_RESET(ch) != 0)
    BUFFER_WRITE("InqR: %ld\n", (long)GET_FAVORED_TERRAIN_RESET(ch));
  if (GET_KAPAK_SALIVA_HEALING_COOLDOWN(ch) != 0)
    BUFFER_WRITE("KpkS: %d\n", GET_KAPAK_SALIVA_HEALING_COOLDOWN(ch));
  if (SCRIPT(ch))
  {
    for (t = TRIGGERS(SCRIPT(ch)); t; t = t->next)
      BUFFER_WRITE("Trig: %d\n", GET_TRIG_VNUM(t));
  }

  if (ch->desc)
  {
    BUFFER_WRITE("GMCP: %d\n", ch->desc->pProtocol->bGMCP);
    ch->player_specials->saved.color_256 =
        ch->desc->pProtocol->pVariables[eMSDP_256_COLORS]->ValueInt;
    BUFFER_WRITE("UTF8: %d\n", ch->desc->pProtocol->pVariables[eMSDP_UTF_8]->ValueInt);
  }
  if (ch->player_specials->saved.oracle_mystery || ch->player_specials->saved.oracle_curse)
  {
    const int *r = ch->player_specials->saved.oracle_revelations;
    BUFFER_WRITE("OrWv: %lld %d %d %d %d\n",
                 (long long)ch->player_specials->saved.oracle_waves_day,
                 ch->player_specials->saved.oracle_waves_uses[0],
                 ch->player_specials->saved.oracle_waves_uses[1],
                 ch->player_specials->saved.oracle_waves_uses[2],
                 ch->player_specials->saved.oracle_waves_uses[3]);
    BUFFER_WRITE("OrSt: %lld %d %d %d %d %d\n",
                 (long long)ch->player_specials->saved.oracle_stone_day,
                 ch->player_specials->saved.oracle_stone_uses[0],
                 ch->player_specials->saved.oracle_stone_uses[1],
                 ch->player_specials->saved.oracle_stone_uses[2],
                 ch->player_specials->saved.oracle_stone_uses[3],
                 ch->player_specials->saved.oracle_stone_uses[4]);
    BUFFER_WRITE("OrNa: %lld %d %d\n",
                 (long long)ch->player_specials->saved.oracle_nature_day,
                 ch->player_specials->saved.oracle_nature_uses[0],
                 ch->player_specials->saved.oracle_nature_uses[1]);
    BUFFER_WRITE("OrHv: %lld %d %d %d %d %d %d\n",
                 (long long)ch->player_specials->saved.oracle_heavens_day,
                 ch->player_specials->saved.oracle_heavens_uses[0],
                 ch->player_specials->saved.oracle_heavens_uses[1],
                 ch->player_specials->saved.oracle_heavens_uses[2],
                 ch->player_specials->saved.oracle_heavens_uses[3],
                 ch->player_specials->saved.oracle_heavens_uses[4],
                 ch->player_specials->saved.oracle_heavens_uses[5]);
    BUFFER_WRITE("OrFl: %lld %d %d %d %d %d\n",
                 (long long)ch->player_specials->saved.oracle_flame_day,
                 ch->player_specials->saved.oracle_flame_uses[0],
                 ch->player_specials->saved.oracle_flame_uses[1],
                 ch->player_specials->saved.oracle_flame_uses[2],
                 ch->player_specials->saved.oracle_flame_uses[3],
                 ch->player_specials->saved.oracle_flame_uses[4]);
    BUFFER_WRITE("OrBn: %lld %d %d %d %d %d %d\n",
                 (long long)ch->player_specials->saved.oracle_bones_day,
                 ch->player_specials->saved.oracle_bones_uses[0],
                 ch->player_specials->saved.oracle_bones_uses[1],
                 ch->player_specials->saved.oracle_bones_uses[2],
                 ch->player_specials->saved.oracle_bones_uses[3],
                 ch->player_specials->saved.oracle_bones_uses[4],
                 ch->player_specials->saved.oracle_bones_uses[5]);
    BUFFER_WRITE("OrLu: %lld %d %d %d %d %d\n",
                 (long long)ch->player_specials->saved.oracle_life_day,
                 ch->player_specials->saved.oracle_life_uses[0],
                 ch->player_specials->saved.oracle_life_uses[1],
                 ch->player_specials->saved.oracle_life_uses[2],
                 ch->player_specials->saved.oracle_life_uses[3],
                 ch->player_specials->saved.oracle_life_uses[4]);
    BUFFER_WRITE("OrBu: %lld %d %d %d %d\n",
                 (long long)ch->player_specials->saved.oracle_battle_day,
                 ch->player_specials->saved.oracle_battle_uses[0],
                 ch->player_specials->saved.oracle_battle_uses[1],
                 ch->player_specials->saved.oracle_battle_uses[2],
                 ch->player_specials->saved.oracle_battle_uses[3]);
    BUFFER_WRITE("OrWf: %d\n", ch->player_specials->saved.oracle_weapon_family);
    BUFFER_WRITE("OrCd: %lld\n", (long long)ch->player_specials->saved.oracle_curse_ready);
    BUFFER_WRITE("OraM: %d\nOraC: %d\nOraR: %d %d %d %d %d %d\n",
                 ch->player_specials->saved.oracle_mystery,
                 ch->player_specials->saved.oracle_curse,
                 r[0], r[1], r[2], r[3], r[4], r[5]);
  }
  BUFFER_WRITE("AmJn: %d\n", GET_CRAFT(ch).ammo_job_remaining);
  BUFFER_WRITE("AmPr: %d\n", GET_PREFERRED_AMMO(ch));
  BUFFER_WRITE("AmEM: %d\nAmJM: %d\n", ch->player_specials->saved.ammo_enhancement_mote,
               GET_CRAFT(ch).ammo_job_enhancement_mote);
  {
    const int *job = GET_CRAFT(ch).ammo_job;
    BUFFER_WRITE("AmJb: %d %d %d %d %d %d %d %d\n",
                 job[0], job[1], job[2], job[3], job[4], job[5], job[6], job[7]);
  }
  BUFFER_WRITE("HpMd: %d\n", GET_HOOPAK_MODE(ch));
  {
    const int *ammo = ch->player_specials->saved.ammo_craft_settings;
    BUFFER_WRITE("AmCf: %d %d %d %d %d %d %d\n", ammo[0], ammo[1], ammo[2], ammo[3], ammo[4], ammo[5], ammo[6]);
  }
  BUFFER_WRITE("XTrm: %d\n", ch->player_specials->saved.color_256);

  if (GET_PREMADE_BUILD_CLASS(ch) != PFDEF_PREMADE_BUILD)
    BUFFER_WRITE("PreB: %d\n", GET_PREMADE_BUILD_CLASS(ch));

  // save device creation cooldown
  if (ch->player_specials->saved.device_creation_cooldown > 0)
    BUFFER_WRITE("DvCD: %ld\n", (long)ch->player_specials->saved.device_creation_cooldown);

  // save devices from do_device here
  if (ch->player_specials->saved.num_inventions > 0)
  {
    int j;
    BUFFER_WRITE("Dvis:\n");
    BUFFER_WRITE("%d\n", ch->player_specials->saved.num_inventions);
    for (i = 0; i < ch->player_specials->saved.num_inventions; i++)
    {
      struct player_invention *inv = &ch->player_specials->saved.inventions[i];
      BUFFER_WRITE("%d\n", i); /* invention index */
      BUFFER_WRITE("%s\n", inv->keywords);
      BUFFER_WRITE("%s\n", inv->short_description);
      BUFFER_WRITE("%s\n", inv->long_description);
      BUFFER_WRITE("%d %d %d %d %ld %ld\n", inv->num_spells, inv->duration, inv->reliability,
           inv->uses, (long)inv->cooldown_expires, (long)inv->disabled_until);
      /* Save spell effects */
      for (j = 0; j < inv->num_spells && j < MAX_INVENTION_SPELLS; j++)
        BUFFER_WRITE("%d\n", inv->spell_effects[j]);
      /* Fill remaining spell slots with -1 */
      for (j = inv->num_spells; j < MAX_INVENTION_SPELLS; j++)
        BUFFER_WRITE("-1\n");

      /* Save chosen spell levels (marker + values for backward compatibility) */
      BUFFER_WRITE("Lvls:\n");
      for (j = 0; j < inv->num_spells && j < MAX_INVENTION_SPELLS; j++)
        BUFFER_WRITE("%d\n", inv->spell_levels[j]);
      for (j = inv->num_spells; j < MAX_INVENTION_SPELLS; j++)
        BUFFER_WRITE("0\n");
    }
    BUFFER_WRITE("-1\n"); /* terminator */
  }

  /* Save skills */
  if (GET_LEVEL(ch) < LVL_IMMORT)
  {
    BUFFER_WRITE("Skil:\n");
    for (i = 1; i < MAX_SKILLS; i++)
    {
      if (GET_SKILL(ch, i))
        BUFFER_WRITE("%d %d\n", i, GET_SKILL(ch, i));
    }
    BUFFER_WRITE("0 0\n");
  }

  /* Save abilities */
  if (GET_LEVEL(ch) < LVL_IMMORT)
  {
    BUFFER_WRITE("Ablt:\n");
    for (i = 1; i <= MAX_ABILITIES; i++)
    {
      if (GET_ABILITY(ch, i))
        BUFFER_WRITE("%d %d\n", i, GET_ABILITY(ch, i));
    }
    BUFFER_WRITE("0 0\n");
  }
  if (GET_LEVEL(ch) < LVL_IMMORT)
  {
    BUFFER_WRITE("AbXP:\n");
    for (i = 1; i <= MAX_ABILITIES; i++)
    {
      if (GET_CRAFT_SKILL_EXP(ch, i))
        BUFFER_WRITE("%d %d\n", i, GET_CRAFT_SKILL_EXP(ch, i));
    }
    BUFFER_WRITE("0 0\n");
  }

  // Save Buffs
  BUFFER_WRITE("Buff:\n");
  for (i = 0; i < MAX_BUFFS; i++)
    BUFFER_WRITE("%d %d %d %d\n", i, GET_BUFF(ch, i, 0), GET_BUFF(ch, i, 1),
                 GET_BUFF(ch, i, 2));
  BUFFER_WRITE("-1 -1 -1\n");
  BUFFER_WRITE("BfLs:\n");
  for (j = 1; j < MAX_BUFF_LISTS; j++)
    for (i = 0; i < MAX_BUFFS; i++)
      if (GET_BUFF_IN_LIST(ch, j, i, 0))
        BUFFER_WRITE("%d %d %d %d %d\n", j, i, GET_BUFF_IN_LIST(ch, j, i, 0),
                     GET_BUFF_IN_LIST(ch, j, i, 1), GET_BUFF_IN_LIST(ch, j, i, 2));
  BUFFER_WRITE("-1 -1 -1 -1\n");

  // Save Bags
  if (GET_BAG_NAME(ch, 1))
    BUFFER_WRITE("Bag1: %s\n", GET_BAG_NAME(ch, 1));
  if (GET_BAG_NAME(ch, 2))
    BUFFER_WRITE("Bag2: %s\n", GET_BAG_NAME(ch, 2));
  if (GET_BAG_NAME(ch, 3))
    BUFFER_WRITE("Bag3: %s\n", GET_BAG_NAME(ch, 3));
  if (GET_BAG_NAME(ch, 4))
    BUFFER_WRITE("Bag4: %s\n", GET_BAG_NAME(ch, 4));
  if (GET_BAG_NAME(ch, 5))
    BUFFER_WRITE("Bag5: %s\n", GET_BAG_NAME(ch, 5));
  if (GET_BAG_NAME(ch, 6))
    BUFFER_WRITE("Bag6: %s\n", GET_BAG_NAME(ch, 6));
  if (GET_BAG_NAME(ch, 7))
    BUFFER_WRITE("Bag7: %s\n", GET_BAG_NAME(ch, 7));
  if (GET_BAG_NAME(ch, 8))
    BUFFER_WRITE("Bag8: %s\n", GET_BAG_NAME(ch, 8));
  if (GET_BAG_NAME(ch, 9))
    BUFFER_WRITE("Bag9: %s\n", GET_BAG_NAME(ch, 9));
  if (GET_BAG_NAME(ch, 10))
    BUFFER_WRITE("Bag0: %s\n", GET_BAG_NAME(ch, 10));

  /* Save Bombs */
  BUFFER_WRITE("Bomb:\n");
  for (i = 0; i < MAX_BOMBS_ALLOWED; i++)
    BUFFER_WRITE("%d\n", GET_BOMB(ch, i));
  BUFFER_WRITE("-1\n");

  // Save Craft mats onhand
  BUFFER_WRITE("CfMt:\n");
  for (i = 0; i < NUM_CRAFT_MATS; i++)
    BUFFER_WRITE("%d\n", GET_CRAFT_MAT(ch, i));
  BUFFER_WRITE("-1\n");

  // Save Craft motes onhand
  BUFFER_WRITE("Mote:\n");
  for (i = 0; i < NUM_CRAFT_MOTES; i++)
    BUFFER_WRITE("%d\n", GET_CRAFT_MOTES(ch, i));
  BUFFER_WRITE("-1\n");

  // Save Craft Affects
  BUFFER_WRITE("CrAf:\n");
  for (i = 0; i < MAX_OBJ_AFFECT; i++)
    BUFFER_WRITE("%d %d %d %d %d\n", i, GET_CRAFT(ch).affected[i].location,
                 GET_CRAFT(ch).affected[i].modifier, GET_CRAFT(ch).affected[i].bonus_type,
                 GET_CRAFT(ch).affected[i].specific);
  BUFFER_WRITE("-1\n");

  // Save Craft Motes
  BUFFER_WRITE("CrMo:\n");
  for (i = 0; i < MAX_OBJ_AFFECT; i++)
    BUFFER_WRITE("%d %d\n", i, GET_CRAFT(ch).motes_required[i]);
  BUFFER_WRITE("-1\n");

  // Save Craft Materials
  BUFFER_WRITE("CrMa:\n");
  for (i = 0; i < NUM_CRAFT_GROUPS; i++)
    BUFFER_WRITE("%d %d %d\n", i, GET_CRAFT(ch).materials[i][0], GET_CRAFT(ch).materials[i][1]);
  BUFFER_WRITE("-1\n");

  // misc craft things
  BUFFER_WRITE("CrMe: %d\n", GET_CRAFT(ch).crafting_method);
  BUFFER_WRITE("CrIT: %d\n", GET_CRAFT(ch).crafting_item_type);
  BUFFER_WRITE("CrSp: %d\n", GET_CRAFT(ch).crafting_specific);
  BUFFER_WRITE("CrSk: %d\n", GET_CRAFT(ch).skill_type);
  BUFFER_WRITE("CrRe: %d\n", GET_CRAFT(ch).crafting_recipe);
  BUFFER_WRITE("CrVt: %d\n", GET_CRAFT(ch).craft_variant);
  BUFFER_WRITE("CrMe: %d\n", GET_CRAFT(ch).crafting_method);
  BUFFER_WRITE("CrEn: %d\n", GET_CRAFT(ch).enhancement);
  BUFFER_WRITE("CrEM: %d\n", GET_CRAFT(ch).enhancement_motes_required);
  BUFFER_WRITE("CrRl: %d\n", GET_CRAFT(ch).skill_roll);
  BUFFER_WRITE("CrDC: %d\n", GET_CRAFT(ch).dc);
  BUFFER_WRITE("CrDu: %d\n", GET_CRAFT(ch).craft_duration);
  BUFFER_WRITE("CrKy: %s\n", GET_CRAFT(ch).keywords);
  BUFFER_WRITE("CrSD: %s\n", GET_CRAFT(ch).short_description);
  BUFFER_WRITE("CrRD: %s\n", GET_CRAFT(ch).room_description);
  BUFFER_WRITE("CrEx: %s\n", GET_CRAFT(ch).ex_description);

  // refining stuff
  BUFFER_WRITE("RM00: %d\n", GET_CRAFT(ch).refining_materials[0][0]);
  BUFFER_WRITE("RM01: %d\n", GET_CRAFT(ch).refining_materials[0][1]);
  BUFFER_WRITE("RM10: %d\n", GET_CRAFT(ch).refining_materials[1][0]);
  BUFFER_WRITE("RM11: %d\n", GET_CRAFT(ch).refining_materials[1][1]);
  BUFFER_WRITE("RM20: %d\n", GET_CRAFT(ch).refining_materials[2][0]);
  BUFFER_WRITE("RM21: %d\n", GET_CRAFT(ch).refining_materials[2][1]);
  BUFFER_WRITE("RRs0: %d\n", GET_CRAFT(ch).refining_result[0]);
  BUFFER_WRITE("RRs1: %d\n", GET_CRAFT(ch).refining_result[1]);
  if (GET_CRAFT(ch).refining_batch_quantity > 0)
    BUFFER_WRITE("RfBQ: %d\n", GET_CRAFT(ch).refining_batch_quantity);

  // resizing stuff
  BUFFER_WRITE("RSSz: %d\n", GET_CRAFT(ch).new_size);
  BUFFER_WRITE("RSMT: %d\n", GET_CRAFT(ch).resize_mat_type);
  BUFFER_WRITE("RSMN: %d\n", GET_CRAFT(ch).resize_mat_num);

  // craft specializations
  if (GET_CRAFT(ch).craft_specialization[0] >= 0)
    BUFFER_WRITE("CSp1: %d\n", GET_CRAFT(ch).craft_specialization[0]);
  if (GET_CRAFT(ch).craft_specialization[1] >= 0)
    BUFFER_WRITE("CSp2: %d\n", GET_CRAFT(ch).craft_specialization[1]);

  BUFFER_WRITE("CrOL: %d\n", GET_CRAFT(ch).obj_level);
  BUFFER_WRITE("CrLA: %d\n", GET_CRAFT(ch).level_adjust);
  BUFFER_WRITE("CrCa: %d\n", GET_CRAFT(ch).catalysts_used);

  if (GET_CRAFT(ch).clan_supply_event[0]) {
    BUFFER_WRITE("ClSE: %s\nClSU: %s\nClSA: %lld\nClST: %lld\n",
      GET_CRAFT(ch).clan_supply_event,GET_CRAFT(ch).clan_supply_uid,
      (long long)GET_CRAFT(ch).clan_supply_account,(long long)GET_CRAFT(ch).clan_supply_at);
  }
  BUFFER_WRITE("CrSN: %d\n", GET_CRAFT(ch).supply_num_required);
  BUFFER_WRITE("CrAS: %d\n", GET_CRAFT(ch).supply_active_slot);

  /* Save individual supply slot cooldowns */
  {
    int slot_idx;
    for (slot_idx = 0; slot_idx < 5; slot_idx++)
    {
      if (GET_CRAFT(ch).supply_slot_cooldowns[slot_idx] > 0)
      {
        BUFFER_WRITE("SuCD: %d %ld\n", slot_idx,
                     (long)GET_CRAFT(ch).supply_slot_cooldowns[slot_idx]);
      }
    }
  }

  /* Save supply order cooldown information (new system) */
  if (GET_CRAFT(ch).supply_cooldown_start_time > 0)
  {
    BUFFER_WRITE("SuCS: %ld\n", (long)GET_CRAFT(ch).supply_cooldown_start_time);
  }
  if (GET_CRAFT(ch).supply_orders_completed_count > 0)
  {
    BUFFER_WRITE("SuCC: %d\n", GET_CRAFT(ch).supply_orders_completed_count);
  }

  BUFFER_WRITE("CrSR: %d\n", GET_SURVEY_ROOMS(ch));
  if (GET_SURVEY_EXP_COOLDOWN(ch) > 0)
    BUFFER_WRITE("SECd: %ld\n", (long)GET_SURVEY_EXP_COOLDOWN(ch));
  BUFFER_WRITE("CrIy: %d\n", GET_CRAFT(ch).instrument_type);
  BUFFER_WRITE("CrIQ: %d\n", GET_CRAFT(ch).instrument_quality);
  BUFFER_WRITE("CrIE: %d\n", GET_CRAFT(ch).instrument_effectiveness);
  BUFFER_WRITE("CrIB: %d\n", GET_CRAFT(ch).instrument_breakability);
  BUFFER_WRITE("CrI1: %d\n", GET_CRAFT(ch).instrument_motes[1]);
  BUFFER_WRITE("CrI2: %d\n", GET_CRAFT(ch).instrument_motes[2]);
  BUFFER_WRITE("CrI3: %d\n", GET_CRAFT(ch).instrument_motes[3]);

  /* Save supply contract slots */
  {
    int slot_idx;
    for (slot_idx = 0; slot_idx < 5; slot_idx++)
    {
      if (GET_CRAFT(ch).supply_slot_active[slot_idx])
      {
        struct supply_contract *slot = &GET_CRAFT(ch).supply_slots[slot_idx];
        BUFFER_WRITE("SuSl: %d %d %d %d %d %d %d %d %d %ld\n", slot_idx, slot->contract_type,
                     slot->recipe, slot->variant, slot->quantity, slot->reward,
                     slot->difficulty_modifier, slot->time_limit, slot->reputation_requirement,
                     (long)slot->expiration_time);
        if (slot->description)
          BUFFER_WRITE("SuSD: %d %s\n", slot_idx, slot->description);
        if (slot->requirements)
          BUFFER_WRITE("SuSR: %d %s\n", slot_idx, slot->requirements);
      }
    }
  }

  /* Save supply contract timing data */
  if (GET_CRAFT(ch).supply_slots_last_refresh > 0)
    BUFFER_WRITE("SuLR: %ld\n", (long)GET_CRAFT(ch).supply_slots_last_refresh);
  if (GET_CRAFT(ch).supply_slots_next_refresh > 0)
    BUFFER_WRITE("SuNR: %ld\n", (long)GET_CRAFT(ch).supply_slots_next_refresh);


  // Save consumables: potions, scrolls, wands and staves
  /* First migrate any old potions if they exist */
  migrate_potions_to_new_system(ch);
  
  /* Save new individual potion system */
  BUFFER_WRITE("Potn:\n");
  BUFFER_WRITE("2\n");  /* Version marker: 2 = new format */
  BUFFER_WRITE("%d\n", ch->player_specials->saved.stored_potion_count);
  
  for (i = 0; i < ch->player_specials->saved.stored_potion_count; i++)
  {
    struct stored_potion *pot = &ch->player_specials->saved.stored_potions[i];
    BUFFER_WRITE("%s\n", pot->name);
    BUFFER_WRITE("%d %d %d %d %d %d %d\n", 
                 pot->cast_level, 
                 pot->spells[0], 
                 pot->spells[1], 
                 pot->spells[2],
                 pot->num_spells,
                 pot->quantity,
                 pot->vnum);
  }
  BUFFER_WRITE("-1\n");

  BUFFER_WRITE("Scrl:\n");
  for (i = 0; i < MAX_SPELLS; i++)
    if (STORED_SCROLLS(ch, i) > 0)
      BUFFER_WRITE("%d %d\n", i, STORED_SCROLLS(ch, i));
  BUFFER_WRITE("-1\n");

  BUFFER_WRITE("Stav:\n");
  for (i = 0; i < MAX_SPELLS; i++)
    if (STORED_STAVES(ch, i) > 0)
      BUFFER_WRITE("%d %d\n", i, STORED_STAVES(ch, i));
  BUFFER_WRITE("-1\n");

  BUFFER_WRITE("Wand:\n");
  for (i = 0; i < MAX_SPELLS; i++)
    if (STORED_WANDS(ch, i) > 0)
      BUFFER_WRITE("%d %d\n", i, STORED_WANDS(ch, i));
  BUFFER_WRITE("-1\n");
  // End save consumables

  BUFFER_WRITE("Disc:\n");
  for (i = 0; i < NUM_ALC_DISCOVERIES; i++)
    BUFFER_WRITE("%d\n", KNOWS_DISCOVERY(ch, i));
  BUFFER_WRITE("-1\n");
  BUFFER_WRITE("GrDs: %d\n", GET_GRAND_DISCOVERY(ch));

  BUFFER_WRITE("LrEn:\n");
  for (i = 0; i < NUM_CLASSES; i++)
    BUFFER_WRITE("%d\n", GET_LOREMASTER_ENTRY_CLASS(ch, i));
  BUFFER_WRITE("-1\n");
  BUFFER_WRITE("LrAd:\n");
  for (i = 0; i < MAX_LOREMASTER_LEVELS; i++)
    BUFFER_WRITE("%d\n", GET_LOREMASTER_CASTER_CLASS(ch, i));
  BUFFER_WRITE("-1\n");
  BUFFER_WRITE("LrSc:\n");
  for (i = 0; i < NUM_LOREMASTER_SECRETS; i++)
    BUFFER_WRITE("%d\n", KNOWS_LOREMASTER_SECRET(ch, i));
  BUFFER_WRITE("-1\n");
  BUFFER_WRITE("LrIM: %d\n", GET_LOREMASTER_INSTANT_MASTERY_SKILL(ch));
  BUFFER_WRITE("LrAK: %d\n", GET_LOREMASTER_APPLICABLE_KNOWLEDGE_FEAT(ch));
  BUFFER_WRITE("LrNf: %d\n", GET_LOREMASTER_NEWFOUND_CLASS(ch));
  BUFFER_WRITE("LrMn: %d\n", GET_LOREMASTER_MORE_NEWFOUND_CLASS(ch));

  BUFFER_WRITE("Mrcy:\n");
  for (i = 0; i < NUM_PALADIN_MERCIES; i++)
    BUFFER_WRITE("%d\n", KNOWS_MERCY(ch, i));
  BUFFER_WRITE("-1\n");

  BUFFER_WRITE("FDQs:\n");
  for (i = 0; i < 100; i++)
    if (ch->player_specials->saved.failed_dialogue_quests[i] > 0)
      BUFFER_WRITE("%d\n", ch->player_specials->saved.failed_dialogue_quests[i]);
  BUFFER_WRITE("-1\n");

  BUFFER_WRITE("Clty:\n");
  for (i = 0; i < NUM_BLACKGUARD_CRUELTIES; i++)
    BUFFER_WRITE("%d\n", KNOWS_CRUELTY(ch, i));
  BUFFER_WRITE("-1\n");

  BUFFER_WRITE("Judg:\n");
  for (i = 0; i < NUM_INQ_JUDGEMENTS; i++)
    BUFFER_WRITE("%d\n", IS_JUDGEMENT_ACTIVE(ch, i));
  BUFFER_WRITE("-1\n");

  /* Inquisitor Greater Judgment selection */
  BUFFER_WRITE("GjTp: %d\n", ch->player_specials->inq_greater_judgment_type);

  BUFFER_WRITE("Lang:\n");
  for (i = 0; i < NUM_LANGUAGES; i++)
    BUFFER_WRITE("%d\n", ch->player_specials->saved.languages_known[i]);
  BUFFER_WRITE("-1\n");

  /* Save Combat Feats */
  for (i = 0; i < NUM_CFEATS; i++)
  {
    sprintascii(bits, ch->char_specials.saved.combat_feats[i][0]);
    sprintascii(bits2, ch->char_specials.saved.combat_feats[i][1]);
    sprintascii(bits3, ch->char_specials.saved.combat_feats[i][2]);
    sprintascii(bits4, ch->char_specials.saved.combat_feats[i][3]);
    BUFFER_WRITE("CbFt: %d %s %s %s %s\n", i, bits, bits2, bits3, bits4);
  }

  /* Save School Feats */
  for (i = 0; i < NUM_SFEATS; i++)
  {
    sprintascii(bits, ch->char_specials.saved.school_feats[i]);
    BUFFER_WRITE("SclF: %d %s\n", i, bits);
  }

  /* Save Skill Foci */
  BUFFER_WRITE("SklF:\n");
  for (i = 0; i < MAX_ABILITIES; i++)
  {
    BUFFER_WRITE("%d ", i);
    for (j = 0; j < NUM_SKFEATS; j++)
    {
      BUFFER_WRITE("%d ", ch->player_specials->saved.skill_focus[i][j]);
    }
    BUFFER_WRITE("\n");
  }
  BUFFER_WRITE("-1 -1 -1\n");

  epic_snapshot_ward(ch);
  BUFFER_WRITE("EpCh: %d %d %d %d %d %d %d %d %d %d %d %d\n", EPIC_CHOICES(ch).craft_category,
               EPIC_CHOICES(ch).capacity_class, EPIC_CHOICES(ch).powers[0], EPIC_CHOICES(ch).powers[1],
               EPIC_CHOICES(ch).powers[2], EPIC_CHOICES(ch).powers[3], EPIC_CHOICES(ch).powers[4], EPIC_CHOICES(ch).powers[5], EPIC_CHOICES(ch).summon_doctrine, EPIC_CHOICES(ch).companion_element, EPIC_CHOICES(ch).anatomy_weapon, EPIC_CHOICES(ch).discipline);
  BUFFER_WRITE("EpTm: %ld %ld %ld %ld %ld %ld %ld %ld %d\n", (long)EPIC_TIMERS(ch).ready[0],
               (long)EPIC_TIMERS(ch).ready[1], (long)EPIC_TIMERS(ch).ready[2], (long)EPIC_TIMERS(ch).ready[3],
               (long)EPIC_TIMERS(ch).armed[0], (long)EPIC_TIMERS(ch).armed[1], (long)EPIC_TIMERS(ch).armed[2],
               (long)EPIC_TIMERS(ch).ward_expiry, EPIC_TIMERS(ch).ward_type);

  for(i=0;i<14;i++) BUFFER_WRITE("E2Cd: %d %lld\n",i,(long long)EPIC_SECOND(ch).ready[i]);
  {
    struct epic_second_state *e=&EPIC_SECOND(ch);
    BUFFER_WRITE("E2St: %lld %lld %lld %lld %lld %lld %lld %lld %lld %d %d %d %d %d\n",
      (long long)e->rebuttal,(long long)e->aegis_expiry,(long long)e->infusion_expiry,(long long)e->infusion_proc,(long long)e->command_expiry,(long long)e->smite_expiry,(long long)e->bomb_expiry,(long long)e->bulwark_next,(long long)e->bulwark_end,e->aegis_hp,e->bomb_slot,e->bulwark_dc,e->bulwark_pulses,e->smite_class);
    if(*e->weapon_id) BUFFER_WRITE("E2Wp: %s\n",e->weapon_id);
    if(*e->golem_uuid) BUFFER_WRITE("E2Gm: %s\n",e->golem_uuid);
    if(*e->command_uuid) BUFFER_WRITE("E2Cm: %s\n",e->command_uuid);
  }

  for(i=0;i<CI_COOLDOWNS;i++) BUFFER_WRITE("CiCd: %d %lld\n",i,(long long)CI_READY(ch,i));
  for(i=0;i<11;i++) BUFFER_WRITE("E3Cd: %d %lld\n",i,(long long)EPIC_THIRD(ch).ready[i]);
  for(i=0;i<20;i++) BUFFER_WRITE("E3St: %d %lld\n",i,EPIC_THIRD(ch).value[i]);

  /* Save feats */
  BUFFER_WRITE("Feat:\n");
  for (i = 1; i < NUM_FEATS; i++)
  {
    if (HAS_REAL_FEAT(ch, i))
      BUFFER_WRITE("%d %d\n", i, HAS_REAL_FEAT(ch, i));
  }
  BUFFER_WRITE("0 0\n");

  /* Save perks */
  if (HAS_REAL_FEAT(ch, FEAT_PRACTICED_SPELLCASTER))
    for (i = 0; i < NUM_CLASSES; i++)
      if (ch->char_specials.saved.practiced_spellcaster_classes[i])
        BUFFER_WRITE("PScC: %d\n", i);

  BUFFER_WRITE("Perk:\n");
  {
    struct char_perk_data *perk;
    for (perk = ch->player_specials->saved.perks; perk != NULL; perk = perk->next)
    {
      BUFFER_WRITE("%d %d %d\n", perk->perk_id, perk->perk_class, perk->current_rank);
    }
  }
  BUFFER_WRITE("0 0 0\n");

  /* Save perk points per class */
  BUFFER_WRITE("PPts:\n");
  for (i = 0; i < NUM_CLASSES; i++)
  {
    BUFFER_WRITE("%d %d\n", i, get_perk_points(ch, i));
  }
  BUFFER_WRITE("-1 -1\n");

  /* Save stage progression */
  BUFFER_WRITE("PStg: %d\n", ch->player_specials->saved.stage_info.current_stage);
  BUFFER_WRITE("PSXp: %d\n", ch->player_specials->saved.stage_info.stage_exp);
  BUFFER_WRITE("PMig: %d\n", ch->player_specials->saved.perk_legacy_migrated ? 1 : 0);
  BUFFER_WRITE("PSMg: %d\n", ch->player_specials->saved.sorcerer_perks_migrated ? 1 : 0);

  /* Save perk toggles as hex string (32 bytes = 256 bits = 64 hex chars) */
  BUFFER_WRITE("PTog: ");
  for (i = 0; i < 32; i++)
  {
    BUFFER_WRITE("%02x", ch->player_specials->saved.perk_toggles[i]);
  }
  BUFFER_WRITE("\n");

  /* Save Perfect Kill data */
  BUFFER_WRITE("PKil: %ld %d\n", (long)ch->player_specials->saved.perfect_kill_last_combat,
               ch->player_specials->saved.perfect_kill_used ? 1 : 0);

  /* Save Chimeric Transmutation (Alchemist) data */
  BUFFER_WRITE("PCBr: %ld %d\n", (long)ch->player_specials->saved.chimeric_breath_last_combat,
               ch->player_specials->saved.chimeric_breath_used ? 1 : 0);

  /* Save Artificer Spell-Stored Cascade data */
  BUFFER_WRITE("PCSc: %ld %d\n", (long)ch->player_specials->saved.cascade_last_combat,
               ch->player_specials->saved.cascade_used ? 1 : 0);

  /* Save Artificer Stable Circuitry II cooldown */
  BUFFER_WRITE("PASC: %ld\n", (long)ch->player_specials->saved.stable_circuitry_ii_cooldown);

  /* Save Artificer Field Recompiler cooldown */
  BUFFER_WRITE("PAFR: %ld\n", (long)ch->player_specials->saved.field_recompiler_cooldown);

  /* Save Artificer Infusion & Battlefield Support cooldown/bonus state */
  BUFFER_WRITE("PAFI: %ld\n", (long)ch->player_specials->saved.flash_insight_cooldown);
  BUFFER_WRITE("PAEI: %ld\n", (long)ch->player_specials->saved.emergency_infusion_cooldown);
  BUFFER_WRITE("PAFB: %d %ld\n", ch->player_specials->saved.flash_insight_bonus,
               (long)ch->player_specials->saved.flash_insight_expires);
  BUFFER_WRITE("PAFS: %d\n", ch->player_specials->saved.flash_insight_survival_only ? 1 : 0);
  BUFFER_WRITE("PAAP: %ld\n", (long)ch->player_specials->saved.aegis_protocol_cooldown);
  BUFFER_WRITE("PASI: %ld\n", (long)ch->player_specials->saved.soulbound_infusion_cooldown);
  BUFFER_WRITE("PASM: %ld\n", (long)ch->player_specials->saved.siege_frame_slam_cooldown);
  BUFFER_WRITE("PAOM: %ld\n", (long)ch->player_specials->saved.omni_forge_commander_cooldown);
  BUFFER_WRITE("PAOF: %d\n", ch->player_specials->saved.omni_forge_free_command ? 1 : 0);

  /* Save Maximize Spell cooldown */
  BUFFER_WRITE("PMxS: %ld\n", (long)ch->player_specials->saved.maximize_spell_cooldown);

  /* Save Empower Spell cooldown and uses */
  BUFFER_WRITE("PEmS: %ld %d\n", (long)ch->player_specials->saved.empower_spell_cooldown,
               ch->player_specials->saved.empower_spell_uses);

  /* Save Master of Elements preference */
  BUFFER_WRITE("PMoE: %d\n", ch->player_specials->saved.master_of_elements_type);

  /* Save Power Strike value */
  BUFFER_WRITE("PwSt: %d\n", ch->player_specials->saved.power_strike);

  /* Save Persistent Spell cooldown, uses, and active flag */
  BUFFER_WRITE("PPsS: %ld %d %d\n", (long)ch->player_specials->saved.persistent_spell_cooldown,
               ch->player_specials->saved.persistent_spell_uses,
               ch->player_specials->saved.persistent_spell_active ? 1 : 0);

  /* Save Split Enchantment cooldown */
  BUFFER_WRITE("PSpE: %ld\n", (long)ch->player_specials->saved.split_enchantment_cooldown);

  /* Save Defensive Casting timer */
  if (ch->player_specials->saved.defensive_casting_timer > 0)
  {
    BUFFER_WRITE("PDCt: %d\n", ch->player_specials->saved.defensive_casting_timer);
  }

  /* Save Arcane Recovery cooldown */
  BUFFER_WRITE("PARc: %ld\n", (long)ch->player_specials->saved.arcane_recovery_cooldown);

  /* Save Spell Shield timer */
  if (ch->player_specials->saved.spell_shield_timer > 0)
  {
    BUFFER_WRITE("PSSt: %d\n", ch->player_specials->saved.spell_shield_timer);
  }

  /* Save Spell Shield cooldown */
  BUFFER_WRITE("PSSc: %ld\n", (long)ch->player_specials->saved.spell_shield_cooldown);

  /* Save Void Strike timer */
  if (ch->player_specials->saved.void_strike_timer > 0)
  {
    BUFFER_WRITE("PVSt: %d\n", ch->player_specials->saved.void_strike_timer);
  }

  /* Save Void Strike cooldown */
  BUFFER_WRITE("PVSc: %ld\n", (long)ch->player_specials->saved.void_strike_cooldown);

  /* Save Firesnake timer */
  if (ch->player_specials->saved.firesnake_timer > 0)
  {
    BUFFER_WRITE("PFSt: %d\n", ch->player_specials->saved.firesnake_timer);
  }

  /* Save Elemental Embodiment timer and type */
  if (ch->player_specials->saved.elemental_embodiment_timer > 0)
  {
    BUFFER_WRITE("PEEt: %d %d\n", ch->player_specials->saved.elemental_embodiment_timer,
                 ch->player_specials->saved.elemental_embodiment_type);
  }

  /* Save Metamagic Reduction cooldown and uses */
  BUFFER_WRITE("PMRd: %ld %d\n", (long)ch->player_specials->saved.metamagic_reduction_cooldown,
               ch->player_specials->saved.metamagic_reduction_uses);

  /* Save Elemental Mastery cooldown and active state */
  BUFFER_WRITE("PEMa: %ld %d\n", (long)ch->player_specials->saved.elemental_mastery_cooldown,
               ch->player_specials->saved.elemental_mastery_active ? 1 : 0);

  /* Save Summoner Preferred Element */
  BUFFER_WRITE("SPEl: %d\n", ch->player_specials->saved.summoner_preferred_element);

  /* Save evolutions */
  BUFFER_WRITE("Evol:\n");
  for (i = 1; i < NUM_EVOLUTIONS; i++)
  {
    if (HAS_REAL_EVOLUTION(ch, i))
      BUFFER_WRITE("%d %d\n", i, HAS_REAL_EVOLUTION(ch, i));
  }
  BUFFER_WRITE("0 0\n");

  /* Save temp evolutions */
  BUFFER_WRITE("TEvo:\n");
  for (i = 1; i < NUM_EVOLUTIONS; i++)
  {
    if (HAS_TEMP_EVOLUTION(ch, i))
      BUFFER_WRITE("%d %d\n", i, HAS_TEMP_EVOLUTION(ch, i));
  }
  BUFFER_WRITE("0 0\n");

  /* Save known evolutions */
  BUFFER_WRITE("KEvo:\n");
  for (i = 1; i < NUM_EVOLUTIONS; i++)
  {
    if (KNOWS_EVOLUTION(ch, i))
      BUFFER_WRITE("%d %d\n", i, KNOWS_EVOLUTION(ch, i));
  }
  BUFFER_WRITE("0 0\n");

  /* spell prep system */
  save_spell_prep_queue(fl, ch);
  save_innate_magic_queue(fl, ch);
  save_spell_collection(fl, ch);
  save_known_spells(fl, ch);
  /* end spell prep system */

  // Save memorizing list of prayers, prayed list and times
  /* Note: added metamagic to pfile.  19.01.2015 Ornir */
  BUFFER_WRITE("Pryg:\n");
  for (i = 0; i < MAX_MEM; i++)
  {
    BUFFER_WRITE("%d ", i);
    for (j = 0; j < NUM_CASTERS; j++)
    {
      if (PREPARATION_QUEUE(ch, i, j).spell < MAX_SPELLS)
        BUFFER_WRITE("%d ", PREPARATION_QUEUE(ch, i, j).spell);
      else
        BUFFER_WRITE("0 ");
    }
    BUFFER_WRITE("\n");
  }
  BUFFER_WRITE("Prgm:\n");
  for (i = 0; i < MAX_MEM; i++)
  {
    BUFFER_WRITE("%d ", i);
    for (j = 0; j < NUM_CASTERS; j++)
    {
      if (PREPARATION_QUEUE(ch, i, j).spell < MAX_SPELLS)
        BUFFER_WRITE("%d ", PREPARATION_QUEUE(ch, i, j).metamagic);
      else
        BUFFER_WRITE("0 ");
    }
    BUFFER_WRITE("\n");
  }
  BUFFER_WRITE("-1 -1\n");
  BUFFER_WRITE("Pryd:\n");
  for (i = 0; i < MAX_MEM; i++)
  {
    BUFFER_WRITE("%d ", i);
    for (j = 0; j < NUM_CASTERS; j++)
    {
      BUFFER_WRITE("%d ", PREPARED_SPELLS(ch, i, j).spell);
    }
    BUFFER_WRITE("\n");
  }
  BUFFER_WRITE("-1 -1\n");

  BUFFER_WRITE("Pryt:\n");
  for (i = 0; i < MAX_MEM; i++)
  {
    BUFFER_WRITE("%d ", i);
    for (j = 0; j < NUM_CASTERS; j++)
    {
      BUFFER_WRITE("%d ", PREP_TIME(ch, i, j));
    }
    BUFFER_WRITE("\n");
  }
  BUFFER_WRITE("-1 -1\n");

  BUFFER_WRITE("Prdm:\n");
  for (i = 0; i < MAX_MEM; i++)
  {
    BUFFER_WRITE("%d ", i);
    for (j = 0; j < NUM_CASTERS; j++)
    {
      BUFFER_WRITE("%d ", PREPARED_SPELLS(ch, i, j).metamagic);
    }
    BUFFER_WRITE("\n");
  }
  BUFFER_WRITE("-1 -1\n");

  // class levels
  BUFFER_WRITE("CLvl:\n");
  for (i = 0; i < MAX_CLASSES; i++)
  {
    BUFFER_WRITE("%d %d\n", i, CLASS_LEVEL(ch, i));
  }
  BUFFER_WRITE("-1 -1\n");

  // coordinate location
  BUFFER_WRITE("CLoc:\n");
  BUFFER_WRITE("%d %d\n", ch->coords[0], ch->coords[1]);

  // warding, etc..
  BUFFER_WRITE("Ward:\n");
  for (i = 0; i < MAX_WARDING; i++)
  {
    BUFFER_WRITE("%d %d\n", i, GET_WARDING(ch, i));
  }
  BUFFER_WRITE("-1 -1\n");

  // spec abilities
  BUFFER_WRITE("SpAb:\n");
  for (i = 0; i < MAX_CLASSES; i++)
  {
    BUFFER_WRITE("%d %d\n", i, GET_SPEC_ABIL(ch, i));
  }
  BUFFER_WRITE("-1 -1\n");

  // favored enemies (rangers)
  BUFFER_WRITE("FaEn:\n");
  for (i = 0; i < MAX_ENEMIES; i++)
  {
    BUFFER_WRITE("%d %d\n", i, GET_FAVORED_ENEMY(ch, i));
  }
  BUFFER_WRITE("-1 -1\n");

  // favored terrains (inquisitors)
  BUFFER_WRITE("FaTr:\n");
  for (i = 0; i < MAX_ENEMIES; i++)
  {
    BUFFER_WRITE("%d %d\n", i, GET_FAVORED_TERRAINS(ch, i));
  }
  BUFFER_WRITE("-1 -1\n");

  /* save_char(x, 1) will skip this block (i.e. not saving events)
     this is necessary due to clearing events that occurs immediately
     before extract_char_final() in extract_char() -Zusuk */
  if (mode != 1)
  {
    /* Save events */
    /* Not going to save every event */
    BUFFER_WRITE("Evnt:\n");
    /* Order:  Event-ID   Duration */
    /* eSTRUGGLE - don't need to save this */
    if ((pMudEvent = char_has_mud_event(ch, eINVISIBLE_ROGUE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_INVISIBLE_ROGUE) -
                       daily_uses_remaining(ch, FEAT_INVISIBLE_ROGUE));
    if ((pMudEvent = char_has_mud_event(ch, eVANISHED)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_VANISH) - daily_uses_remaining(ch, FEAT_VANISH));
    if ((pMudEvent = char_has_mud_event(ch, eVANISH)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_VANISH) - daily_uses_remaining(ch, FEAT_VANISH));
    if ((pMudEvent = char_has_mud_event(ch, eTAUNT)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eTAUNTED)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eINTIMIDATED)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eINTIMIDATE_COOLDOWN)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eRAGE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_RAGE) - daily_uses_remaining(ch, FEAT_RAGE));
    if ((pMudEvent = char_has_mud_event(ch, eSACRED_FLAMES)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SACRED_FLAMES) -
                       daily_uses_remaining(ch, FEAT_SACRED_FLAMES));
    if ((pMudEvent = char_has_mud_event(ch, eINNER_FIRE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_INNER_FIRE) - daily_uses_remaining(ch, FEAT_INNER_FIRE));
    if ((pMudEvent = char_has_mud_event(ch, eMUTAGEN)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_MUTAGEN) - daily_uses_remaining(ch, FEAT_MUTAGEN));
    if ((pMudEvent = char_has_mud_event(ch, eCRIPPLING_CRITICAL)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_CRIPPLING_CRITICAL) -
                       daily_uses_remaining(ch, FEAT_CRIPPLING_CRITICAL));
    if ((pMudEvent = char_has_mud_event(ch, eDEFENSIVE_STANCE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_DEFENSIVE_STANCE) -
                       daily_uses_remaining(ch, FEAT_DEFENSIVE_STANCE));
    if ((pMudEvent = char_has_mud_event(ch, eINSECTBEING)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_INSECTBEING) -
                       daily_uses_remaining(ch, FEAT_INSECTBEING));
    if ((pMudEvent = char_has_mud_event(ch, eCRYSTALFIST)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_CRYSTAL_FIST) -
                       daily_uses_remaining(ch, FEAT_CRYSTAL_FIST));
    if ((pMudEvent = char_has_mud_event(ch, eCRYSTALBODY)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_CRYSTAL_BODY) -
                       daily_uses_remaining(ch, FEAT_CRYSTAL_BODY));
    if ((pMudEvent = char_has_mud_event(ch, eSLA_STRENGTH)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SLA_STRENGTH) -
                       daily_uses_remaining(ch, FEAT_SLA_STRENGTH));
    if ((pMudEvent = char_has_mud_event(ch, eSLA_ENLARGE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SLA_ENLARGE) -
                       daily_uses_remaining(ch, FEAT_SLA_ENLARGE));
    if ((pMudEvent = char_has_mud_event(ch, eSLA_INVIS)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SLA_INVIS) - daily_uses_remaining(ch, FEAT_SLA_INVIS));
    if ((pMudEvent = char_has_mud_event(ch, eSLA_LEVITATE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SLA_LEVITATE) -
                       daily_uses_remaining(ch, FEAT_SLA_LEVITATE));
    if ((pMudEvent = char_has_mud_event(ch, eSLA_DARKNESS)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SLA_DARKNESS) -
                       daily_uses_remaining(ch, FEAT_SLA_DARKNESS));
    if ((pMudEvent = char_has_mud_event(ch, eSLA_FAERIE_FIRE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SLA_FAERIE_FIRE) -
                       daily_uses_remaining(ch, FEAT_SLA_FAERIE_FIRE));
    if ((pMudEvent = char_has_mud_event(ch, eLAYONHANDS)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_LAYHANDS) - daily_uses_remaining(ch, FEAT_LAYHANDS));
    if ((pMudEvent = char_has_mud_event(ch, eTOUCHOFCORRUPTION)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_TOUCH_OF_CORRUPTION) -
                       daily_uses_remaining(ch, FEAT_TOUCH_OF_CORRUPTION));
    if ((pMudEvent = char_has_mud_event(ch, eJUDGEMENT)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_JUDGEMENT) - daily_uses_remaining(ch, FEAT_JUDGEMENT));
    if ((pMudEvent = char_has_mud_event(ch, eTRUEJUDGEMENT)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_TRUE_JUDGEMENT) -
                       daily_uses_remaining(ch, FEAT_TRUE_JUDGEMENT));
    if ((pMudEvent = char_has_mud_event(ch, eLICH_TOUCH)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_LICH_TOUCH) - daily_uses_remaining(ch, FEAT_LICH_TOUCH));
    if ((pMudEvent = char_has_mud_event(ch, eLICH_FEAR)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_LICH_FEAR) - daily_uses_remaining(ch, FEAT_LICH_FEAR));
    if ((pMudEvent = char_has_mud_event(ch, eLICH_REJUV)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eCHILDRENOFTHENIGHT)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_VAMPIRE_CHILDREN_OF_THE_NIGHT) -
                       daily_uses_remaining(ch, FEAT_VAMPIRE_CHILDREN_OF_THE_NIGHT));
    if ((pMudEvent = char_has_mud_event(ch, eVAMPIREENERGYDRAIN)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_VAMPIRE_ENERGY_DRAIN) -
                       daily_uses_remaining(ch, FEAT_VAMPIRE_ENERGY_DRAIN));
    if ((pMudEvent = char_has_mud_event(ch, eVAMPIREBLOODDRAIN)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_VAMPIRE_BLOOD_DRAIN) -
                       daily_uses_remaining(ch, FEAT_VAMPIRE_BLOOD_DRAIN));
    if ((pMudEvent = char_has_mud_event(ch, eBANE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_BANE) - daily_uses_remaining(ch, FEAT_BANE));
    if ((pMudEvent = char_has_mud_event(ch, eMASTERMIND)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_MASTER_OF_THE_MIND) -
                       daily_uses_remaining(ch, FEAT_MASTER_OF_THE_MIND));
    if ((pMudEvent = char_has_mud_event(ch, eDANCINGWEAPON)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eSPIRITUALWEAPON)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eCHANNELENERGY)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_CHANNEL_ENERGY) -
                       daily_uses_remaining(ch, FEAT_CHANNEL_ENERGY));
    if ((pMudEvent = char_has_mud_event(ch, eEMPTYBODY)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_EMPTY_BODY) - daily_uses_remaining(ch, FEAT_EMPTY_BODY));
    if ((pMudEvent = char_has_mud_event(ch, eWHOLENESSOFBODY)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_WHOLENESS_OF_BODY) -
                       daily_uses_remaining(ch, FEAT_WHOLENESS_OF_BODY));
    if ((pMudEvent = char_has_mud_event(ch, eRENEWEDDEFENSE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_RENEWED_DEFENSE) -
                       daily_uses_remaining(ch, FEAT_RENEWED_DEFENSE));
    if ((pMudEvent = char_has_mud_event(ch, eRENEWEDVIGOR)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_RP_RENEWED_VIGOR) -
                       daily_uses_remaining(ch, FEAT_RP_RENEWED_VIGOR));
    if ((pMudEvent = char_has_mud_event(ch, eTREATINJURY)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eDEATHARROW)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eQUIVERINGPALM)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eANIMATEDEAD)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_ANIMATE_DEAD) -
                       daily_uses_remaining(ch, FEAT_ANIMATE_DEAD));
    if ((pMudEvent = char_has_mud_event(ch, eSTUNNINGFIST)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_STUNNING_FIST) -
                       daily_uses_remaining(ch, FEAT_STUNNING_FIST));
    if ((pMudEvent = char_has_mud_event(ch, eSURPRISE_ACCURACY)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_RP_SURPRISE_ACCURACY) -
                       daily_uses_remaining(ch, FEAT_RP_SURPRISE_ACCURACY));
    if ((pMudEvent = char_has_mud_event(ch, eCOME_AND_GET_ME)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_RP_COME_AND_GET_ME) -
                       daily_uses_remaining(ch, FEAT_RP_COME_AND_GET_ME));
    if ((pMudEvent = char_has_mud_event(ch, ePOWERFUL_BLOW)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_RP_POWERFUL_BLOW) -
                       daily_uses_remaining(ch, FEAT_RP_POWERFUL_BLOW));
    if ((pMudEvent = char_has_mud_event(ch, eD_ROLL)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_DEFENSIVE_ROLL) -
                       daily_uses_remaining(ch, FEAT_DEFENSIVE_ROLL));
    if ((pMudEvent = char_has_mud_event(ch, eLAST_WORD)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_LAST_WORD) - daily_uses_remaining(ch, FEAT_LAST_WORD));
    if ((pMudEvent = char_has_mud_event(ch, ePURIFY)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_REMOVE_DISEASE) -
                       daily_uses_remaining(ch, FEAT_REMOVE_DISEASE));
    if ((pMudEvent = char_has_mud_event(ch, eC_ANIMAL)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_ANIMAL_COMPANION) -
                       daily_uses_remaining(ch, FEAT_ANIMAL_COMPANION));
    if ((pMudEvent = char_has_mud_event(ch, eC_DRAGONMOUNT)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_DRAGON_BOND) -
                       daily_uses_remaining(ch, FEAT_DRAGON_BOND));
    if ((pMudEvent = char_has_mud_event(ch, eC_EIDOLON)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_EIDOLON) - daily_uses_remaining(ch, FEAT_EIDOLON));
    if ((pMudEvent = char_has_mud_event(ch, eC_FAMILIAR)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SUMMON_FAMILIAR) -
                       daily_uses_remaining(ch, FEAT_SUMMON_FAMILIAR));
    if ((pMudEvent = char_has_mud_event(ch, eC_MOUNT)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_CALL_MOUNT) - daily_uses_remaining(ch, FEAT_CALL_MOUNT));
    if ((pMudEvent = char_has_mud_event(ch, eSUMMONSHADOW)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SUMMON_SHADOW) -
                       daily_uses_remaining(ch, FEAT_SUMMON_SHADOW));
    if ((pMudEvent = char_has_mud_event(ch, eTURN_UNDEAD)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_TURN_UNDEAD) -
                       daily_uses_remaining(ch, FEAT_TURN_UNDEAD));
    if ((pMudEvent = char_has_mud_event(ch, eSPELLBATTLE)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    // if ((pMudEvent = char_has_mud_event(ch, eQUEST_COMPLETE)))
    //   BUFFER_WRITE( "%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eDRACBREATH)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_DRACONIC_HERITAGE_BREATHWEAPON) -
                       daily_uses_remaining(ch, FEAT_DRACONIC_HERITAGE_BREATHWEAPON));
    if ((pMudEvent = char_has_mud_event(ch, eDRACCLAWS)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_DRACONIC_HERITAGE_CLAWS) -
                       daily_uses_remaining(ch, FEAT_DRACONIC_HERITAGE_CLAWS));
    if ((pMudEvent = char_has_mud_event(ch, eDRAGBREATH)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_DRAGONBORN_BREATH) -
                       daily_uses_remaining(ch, FEAT_DRAGONBORN_BREATH));
    if ((pMudEvent = char_has_mud_event(ch, eCATSCLAWS)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_TABAXI_CATS_CLAWS) -
                       daily_uses_remaining(ch, FEAT_TABAXI_CATS_CLAWS));
    if ((pMudEvent = char_has_mud_event(ch, eARCANEADEPT)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_METAMAGIC_ADEPT) -
                       daily_uses_remaining(ch, FEAT_METAMAGIC_ADEPT));
    if ((pMudEvent = char_has_mud_event(ch, eCHANNELSPELL)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_CHANNEL_SPELL) -
                       daily_uses_remaining(ch, FEAT_CHANNEL_SPELL));
    if ((pMudEvent = char_has_mud_event(ch, ePSIONICFOCUS)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_PSIONIC_FOCUS) -
                       daily_uses_remaining(ch, FEAT_PSIONIC_FOCUS));
    if ((pMudEvent = char_has_mud_event(ch, eDOUBLEMANIFEST)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_DOUBLE_MANIFEST) -
                       daily_uses_remaining(ch, FEAT_DOUBLE_MANIFEST));
    if ((pMudEvent = char_has_mud_event(ch, eSHADOWCALL)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SHADOW_CALL) -
                       daily_uses_remaining(ch, FEAT_SHADOW_CALL));
    if ((pMudEvent = char_has_mud_event(ch, eSHADOWJUMP)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SHADOW_JUMP) -
                       daily_uses_remaining(ch, FEAT_SHADOW_JUMP));
    if ((pMudEvent = char_has_mud_event(ch, eSHADOWILLUSION)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SHADOW_ILLUSION) -
                       daily_uses_remaining(ch, FEAT_SHADOW_ILLUSION));
    if ((pMudEvent = char_has_mud_event(ch, eSHADOWPOWER)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SHADOW_POWER) -
                       daily_uses_remaining(ch, FEAT_SHADOW_POWER));
    if ((pMudEvent = char_has_mud_event(ch, eEVOBREATH)))
      BUFFER_WRITE("%d %ld\n", pMudEvent->iId, event_time(pMudEvent->pEvent));
    if ((pMudEvent = char_has_mud_event(ch, eTOUCHOFUNDEATH)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_TOUCH_OF_UNDEATH) -
                       daily_uses_remaining(ch, FEAT_TOUCH_OF_UNDEATH));
    if ((pMudEvent = char_has_mud_event(ch, eSTRENGTHOFHONOR)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_STRENGTH_OF_HONOR) -
                       daily_uses_remaining(ch, FEAT_STRENGTH_OF_HONOR));
    if ((pMudEvent = char_has_mud_event(ch, eCROWNOFKNIGHTHOOD)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_CROWN_OF_KNIGHTHOOD) -
                       daily_uses_remaining(ch, FEAT_CROWN_OF_KNIGHTHOOD));
    if ((pMudEvent = char_has_mud_event(ch, eSOULOFKNIGHTHOOD)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SOUL_OF_KNIGHTHOOD) -
                       daily_uses_remaining(ch, FEAT_SOUL_OF_KNIGHTHOOD));
    if ((pMudEvent = char_has_mud_event(ch, eINSPIRECOURAGE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_INSPIRE_COURAGE) -
                       daily_uses_remaining(ch, FEAT_INSPIRE_COURAGE));
    if ((pMudEvent = char_has_mud_event(ch, eWISDOMOFTHEMEASURE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_WISDOM_OF_THE_MEASURE) -
                       daily_uses_remaining(ch, FEAT_WISDOM_OF_THE_MEASURE));
    if ((pMudEvent = char_has_mud_event(ch, eFINALSTAND)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_FINAL_STAND) -
                       daily_uses_remaining(ch, FEAT_FINAL_STAND));
    if ((pMudEvent = char_has_mud_event(ch, eKNIGHTHOODSFLOWER)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_KNIGHTHOODS_FLOWER) -
                       daily_uses_remaining(ch, FEAT_KNIGHTHOODS_FLOWER));
    if ((pMudEvent = char_has_mud_event(ch, eRALLYINGCRY)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_RALLYING_CRY) -
                       daily_uses_remaining(ch, FEAT_RALLYING_CRY));
    if ((pMudEvent = char_has_mud_event(ch, eCOSMICUNDERSTANDING)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_COSMIC_UNDERSTANDING) -
                       daily_uses_remaining(ch, FEAT_COSMIC_UNDERSTANDING));
    if ((pMudEvent = char_has_mud_event(ch, eDRAGOONPOINTS)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_DRAGOON_POINTS) -
                       daily_uses_remaining(ch, FEAT_DRAGOON_POINTS));
    if ((pMudEvent = char_has_mud_event(ch, eC_DRAGONMOUNT)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_DRAGON_BOND) -
                       daily_uses_remaining(ch, FEAT_DRAGON_BOND));
    if ((pMudEvent = char_has_mud_event(ch, eSMITE_EVIL)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SMITE_EVIL) - daily_uses_remaining(ch, FEAT_SMITE_EVIL));
    if ((pMudEvent = char_has_mud_event(ch, eSMITE_GOOD)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_SMITE_GOOD) - daily_uses_remaining(ch, FEAT_SMITE_GOOD));
    if ((pMudEvent = char_has_mud_event(ch, eSMITE_DESTRUCTION)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_DESTRUCTIVE_SMITE) -
                       daily_uses_remaining(ch, FEAT_DESTRUCTIVE_SMITE));
    if ((pMudEvent = char_has_mud_event(ch, eTRUE_LORE)))
      BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent),
                   get_daily_uses(ch, FEAT_TRUE_LORE) - daily_uses_remaining(ch, FEAT_TRUE_LORE));

    /* The new bloodline cooldowns use the same persisted daily-use events. */
    for (i = eBLOODLINE_SHADOWSTRIKE; i <= eBLOODLINE_DESTINED_ARCANA; i++)
      if ((pMudEvent = char_has_mud_event(ch, i)))
      {
        int used = 0;
        if (pMudEvent->sVariables)
          sscanf(pMudEvent->sVariables, "uses:%d", &used);
        BUFFER_WRITE("%d %ld %d\n", pMudEvent->iId, event_time(pMudEvent->pEvent), used);
      }
    BUFFER_WRITE("-1 -1\n");
  }

  /* Save affects */
  if (tmp_aff[0].spell > 0)
  {
    BUFFER_WRITE("Affs:\n");
    for (i = MAX_AFFECT - 1; i >= 0; i--)
    {
      aff = &tmp_aff[i];
      if (aff->spell && aff->spell!=AFFECT_EPIC_DESTINY && !aff->destiny_source)
        BUFFER_WRITE("%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %lld %ld %d %d %d %d %d %lld %lld\n", aff->spell, aff->duration,
                     aff->modifier, aff->location, aff->bitvector[0], aff->bitvector[1],
                     aff->bitvector[2], aff->bitvector[3], aff->bonus_type, aff->specific,
                     aff->bitvector2[0], aff->bitvector2[1], aff->bitvector2[2],
                     aff->bitvector2[3],aff->legendary_flags,(long long)aff->legendary_expiry,aff->epic_source,aff->epic_cl,aff->epic_ward,aff->epic_save_dc,aff->epic_save_type,aff->epic_flags,(long long)aff->epic_baseline,(long long)aff->epic_cast_serial);
    }
    BUFFER_WRITE("0 0 0 0 0 0 0 0 0 0 0 0 0 0\n");
  }

  /* Save Damage Reduction */
  if ((tmp_dr != NULL) || (GET_DR(ch) != NULL))
  {
    struct damage_reduction_type *dr;
    int k = 0, x = 0;
    int max_loops =
        100; /* zusuk put this here to limit the loop, we were having issues with pfiles 10/27/22 */
    int snum[100] = {0}; /* Initialize array to prevent uninitialized value access */
    bool found = false;

    BUFFER_WRITE("DmgR:\n");

    /* DR from affects...*/
    for (dr = tmp_dr; dr != NULL && 0 <= max_loops--; dr = dr->next)
    {
      // dupe check -- only want one DR entry per spell/ability/power
      found = false;
      for (x = 0; x < 100; x++)
      {
        if (snum[x] == dr->spell)
        {
          found = true;
          break;
        }
        else if (snum[x] == 0)
        {
          snum[x] = dr->spell;
          break;
        }
      }
      if (found || x == 100)
        continue;

      BUFFER_WRITE("1 %d %d %d %d\n", dr->amount, dr->max_damage, dr->spell, dr->feat);
      for (k = 0; k < MAX_DR_BYPASS; k++)
      {
        BUFFER_WRITE("%d %d\n", dr->bypass_cat[k], dr->bypass_val[k]);
      }
    }

    /* reset our counter */
    max_loops = 100;

    /* Permanent DR. */
    for (dr = GET_DR(ch); dr != NULL && 0 <= max_loops--; dr = dr->next)
    {
      // dupe check -- only want one DR entry per spell/ability/power
      found = false;
      for (x = 0; x < 100; x++)
      {
        if (snum[x] == dr->spell)
        {
          found = true;
          break;
        }
        else if (snum[x] == 0)
        {
          snum[x] = dr->spell;
          break;
        }
      }
      if (found || x == 100)
        continue;
      BUFFER_WRITE("1 %d %d %d %d\n", dr->amount, dr->max_damage, dr->spell, dr->feat);
      for (k = 0; k < MAX_DR_BYPASS; k++)
      {
        BUFFER_WRITE("%d %d\n", dr->bypass_cat[k], dr->bypass_val[k]);
      }
    }

    /* done close off */
    BUFFER_WRITE("0 0 0 0 0\n");
  }
  /* end DR saving */

  /* Phase 4.5: Save wilderness material storage */
  if (ch->player_specials)
  {
    /* Count non-empty materials */
    int material_count = 0;
    for (i = 0; i < ch->player_specials->saved.stored_material_count; i++)
    {
      if (ch->player_specials->saved.stored_materials[i].quantity > 0)
      {
        material_count++;
      }
    }

    if (material_count > 0)
    {
      BUFFER_WRITE("WMat: %d\n", material_count);
      for (i = 0; i < ch->player_specials->saved.stored_material_count; i++)
      {
        struct material_storage *mat = &ch->player_specials->saved.stored_materials[i];
        if (mat->quantity > 0)
        {
          BUFFER_WRITE("Mat : %d %d %d %d\n", mat->category, mat->subtype, mat->quality,
                       mat->quantity);
        }
      }
    }
  }

  write_aliases_ascii(fl, ch);
  save_char_vars_ascii(fl, ch);

  /* Save account data
     Trying this before file gets closed, before use to be
     at very end of this function 11/28/2017 -Zusuk*/
  if (ch->desc && ch->desc->account)
  {
    for (i = 0; i < MAX_CHARS_PER_ACCOUNT; i++)
    {
      if (ch->desc->account->character_names[i] != NULL &&
          !strcmp(ch->desc->account->character_names[i], GET_NAME(ch)))
        break;
      if (ch->desc->account->character_names[i] == NULL)
        break;
    }

    if (i != MAX_CHARS_PER_ACCOUNT && !IS_SET_AR(PLR_FLAGS(ch), PLR_DELETED))
    {
      /* Free existing string to prevent memory leak */
      if (ch->desc->account->character_names[i] != NULL)
        free(ch->desc->account->character_names[i]);
      ch->desc->account->character_names[i] = strdup(GET_NAME(ch));
    }
    save_account(ch->desc->account);
  }

  {
    bool stream_ok = !ferror(fl);
    if (fclose(fl)) stream_ok = false;
    fl = NULL;
    saved = stream_ok && durable_file_replace(filename, write_buffer, buffer_used);
  }
  if (!saved) log("SYSERR: durable character checkpoint failed for %s", GET_NAME(ch));
restore_character:
  if (fl) fclose(fl);
  free(write_buffer);
#undef BUFFER_WRITE

  /* add affects, dr, etc back in */

  /* More char_to_store code to add spell and eq affections back in. */
  for (i = MAX_AFFECT - 1; i >= 0; i--)
  {
    if (tmp_aff[i].spell)
      affect_to_char(ch, &tmp_aff[i]);
  }

  /* Reapply dr.*/
  if (tmp_dr != NULL)
  {
    GET_DR(ch) = tmp_dr;
  }

  // This will prevent things like item special abilities that send messages to the character
  // when they equip it, since equipment is removed then re-equipped when saving character
  ch->mute_equip_messages = TRUE;

  for (i = 0; i < NUM_WEARS; i++)
  {
    if (char_eq[i])
#ifndef NO_EXTRANEOUS_TRIGGERS
      if (wear_otrigger(char_eq[i], ch, i))
#endif
        equip_char(ch, char_eq[i], i);
#ifndef NO_EXTRANEOUS_TRIGGERS
      else
        obj_to_char(char_eq[i], ch);
#endif
  }

  ch->mute_equip_messages = FALSE;
  ch->legendary_serializing=false;
  legendary_loadout_invalidate(ch);
  (void)legendary_loadout_get(ch);
  religion_blessing_tick(ch);
  if (religion_blessing_value(ch, CHURCH_SAVE)) affect_total(ch);
  GET_HIT(ch)=MIN(legendary_saved_hp,GET_MAX_HIT(ch));
  GET_MOVE(ch)=MIN(legendary_saved_move,GET_MAX_MOVE(ch));
  GET_PSP(ch)=MIN(legendary_saved_psp,GET_MAX_PSP(ch));

  /* end char_to_store code */

  if ((id = get_ptable_by_name(GET_NAME(ch))) < 0)
    return saved;

  /* update the player in the player index */
  if (player_table[id].level != GET_LEVEL(ch))
  {
    save_index = TRUE;
    player_table[id].level = GET_LEVEL(ch);
  }
  if (player_table[id].last != ch->player.time.logon)
  {
    save_index = TRUE;
    player_table[id].last = ch->player.time.logon;
  }
  i = player_table[id].flags;
  if (PLR_FLAGGED(ch, PLR_DELETED))
    SET_BIT(player_table[id].flags, PINDEX_DELETED);
  else
    REMOVE_BIT(player_table[id].flags, PINDEX_DELETED);
  if (PLR_FLAGGED(ch, PLR_NODELETE) || PLR_FLAGGED(ch, PLR_CRYO))
    SET_BIT(player_table[id].flags, PINDEX_NODELETE);
  else
    REMOVE_BIT(player_table[id].flags, PINDEX_NODELETE);

  if (PLR_FLAGGED(ch, PLR_FROZEN) || PLR_FLAGGED(ch, PLR_NOWIZLIST))
    SET_BIT(player_table[id].flags, PINDEX_NOWIZLIST);
  else
    REMOVE_BIT(player_table[id].flags, PINDEX_NOWIZLIST);

  if (player_table[id].flags != i || save_index)
    save_player_index();

  /* Log performance metrics */
  gettimeofday(&end_time, NULL);
  long elapsed_usec =
      (end_time.tv_sec - start_time.tv_sec) * 1000000 + (end_time.tv_usec - start_time.tv_usec);
  long elapsed_ms = elapsed_usec / 1000;

  /* Log if save took more than 260ms */
  if (elapsed_ms > 260)
  {
    log("PERF: save_char(%s) took %ldms (buffer: %zu bytes)", GET_NAME(ch), elapsed_ms,
        buffer_used);
  }
  return saved;
}

/* Separate a 4-character id tag from the data it precedes */
void tag_argument(char *argument, char *tag)
{
  char *tmp = argument, *ttag = tag, *wrt = argument;
  int i;

  for (i = 0; i < 4; i++)
    *(ttag++) = *(tmp++);
  *ttag = '\0';

  while (*tmp == ':' || *tmp == ' ')
    tmp++;

  while (*tmp)
    *(wrt++) = *(tmp++);
  *wrt = '\0';
}

/* Stuff related to the player file cleanup system. */

/* remove_player() removes all files associated with a player who is self-deleted,
 * deleted by an immortal, or deleted by the auto-wipe system (if enabled). */
void remove_player(int pfilepos)
{
  char filename[MAX_STRING_LENGTH] = {'\0'};
  int i;

  if (!*player_table[pfilepos].name)
    return;

  if(!legendary_retire_owner(player_table[pfilepos].id,player_table[pfilepos].name)) {
    log("SYSERR: Deferring deletion of %s: legendary ownership or economic recovery unavailable",player_table[pfilepos].name);
    return;
  }
  /* Unlink all player-owned files */
  for (i = 0; i < MAX_FILES; i++)
  {
    if (get_filename(filename, sizeof(filename), i, player_table[pfilepos].name))
      unlink(filename);
  }

  log("PCLEAN: %s Lev: %d Last: %s", player_table[pfilepos].name, player_table[pfilepos].level,
      asctime(localtime(&player_table[pfilepos].last)));
  player_table[pfilepos].name[0] = '\0';

  /* Update index table. */
  remove_player_from_index(pfilepos);

  save_player_index();
}

void clean_pfiles(void)
{
  int i, ci;

  for (i = 0; i <= top_of_p_table; i++)
  {
    /* We only want to go further if the player isn't protected from deletion
     * and hasn't already been deleted. */
    if (!IS_SET(player_table[i].flags, PINDEX_NODELETE) && *player_table[i].name)
    {
      /* If the player is already flagged for deletion, then go ahead and get
       * rid of him. */
      if (IS_SET(player_table[i].flags, PINDEX_DELETED))
      {
        remove_player(i);
      }
      else
      {
        /* Check to see if the player has overstayed his welcome based on level. */
        for (ci = 0; pclean_criteria[ci].level > -1; ci++)
        {
          if (player_table[i].level <= pclean_criteria[ci].level &&
              ((time(0) - player_table[i].last) > (pclean_criteria[ci].days * SECS_PER_REAL_DAY)))
          {
            remove_player(i);
            break;
          }
        }
        /* If we got this far and the players hasn't been kicked out, then he
         * can stay a little while longer. */
      }
    }
  }
  /* After everything is done, we should rebuild player_index and remove the
   * entries of the players that were just deleted. */
}

/* Load Damage Reduction - load_dr */
static void load_dr(FILE *f1, struct char_data *ch)
{
  struct damage_reduction_type *dr;
  int i, num, num2, num3, num4, num5, n_vars;
  char line[MAX_INPUT_LENGTH + 1];
  int max_loops =
      200; /* zusuk put this here to limit the loop, we were having issues with pfiles 10/27/22 */

  do
  {
    get_line(f1, line);
    n_vars = sscanf(line, "%d %d %d %d %d", &num, &num2, &num3, &num4, &num5);
    if (num > 0)
    {
      /* Set the DR data.*/
      CREATE(dr, struct damage_reduction_type, 1);

      if (n_vars == 5)
      {
        dr->duration = 0; /* Initialize duration field - CRITICAL FIX (loaded from file) */
        dr->amount = num2;
        dr->max_damage = num3;
        dr->spell = num4;
        dr->feat = num5;

        for (i = 0; i < MAX_DR_BYPASS; i++)
        {
          get_line(f1, line);
          n_vars = sscanf(line, "%d %d", &num2, &num3);
          if (n_vars == 2)
          {
            dr->bypass_cat[i] = num2;
            dr->bypass_val[i] = num3;
          }
          else
          {
            log("SYSERR: Invalid dr bypass in pfile (%s), expecting 2 values", GET_NAME(ch));
          }
        }
        dr->next = GET_DR(ch);
        GET_DR(ch) = dr;
      }
      else
      {
        log("SYSERR: Invalid dr in pfile (%s), expecting 5 values", GET_NAME(ch));
      }
    }
  } while (num != 0 && 0 <= max_loops--);
}

static void load_craft_affects(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0, num3 = 0, num4 = 0, num5 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d %d %d %d", &num, &num2, &num3, &num4, &num5);
    if (num != -1)
    {
      GET_CRAFT(ch).affected[num].location = num2;
      GET_CRAFT(ch).affected[num].modifier = num3;
      GET_CRAFT(ch).affected[num].bonus_type = num4;
      GET_CRAFT(ch).affected[num].specific = num5;
    }
  } while (num != -1);
}

static void load_ammo_craft_settings(struct char_data *ch, const char *line)
{
  int values[7], i;
  char *end;
  long value;
  for (i = 0; i < 7; i++)
  {
    while (isspace((unsigned char)*line)) line++;
    errno = 0;
    value = strtol(line, &end, 10);
    if (end == line || errno == ERANGE || value < 0 || value > INT_MAX) return;
    values[i] = value;
    line = end;
  }
  while (isspace((unsigned char)*line)) line++;
  if (*line) return;
  if (values[0] >= NUM_AMMO_CRAFT_RECIPES || values[4] > 8 || values[5] > 5) return;
  for (i = 1; i <= 3; i++) if (values[i] >= NUM_CRAFT_MATS) return;
  if (values[6] != 0 && values[6] != 4 && values[6] != 6 && values[6] != 8 && values[6] != 10 && values[6] != 12) return;
  memcpy(ch->player_specials->saved.ammo_craft_settings, values, sizeof(values));
}

static void load_craft_materials(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0, num3 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d %d", &num, &num2, &num3);
    if (num != -1)
    {
      GET_CRAFT(ch).materials[num][0] = num2;
      GET_CRAFT(ch).materials[num][1] = num3;
    }
  } while (num != -1);
}

static void load_craft_motes_onhand(FILE *fl, struct char_data *ch)
{
  int num = 0;
  char line[MAX_INPUT_LENGTH + 1];

  int i = 0;

  do
  {
    get_line(fl, line);
    sscanf(line, "%d", &num);
    if (num != -1)
      GET_CRAFT_MOTES(ch, i) = num;
    i++;
  } while (num != -1);
}

static void load_craft_motes(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != -1)
    {
      GET_CRAFT(ch).motes_required[num] = num2;
    }
  } while (num != -1);
}

/* Load character's purchased perks */
static void load_perks(FILE *fl, struct char_data *ch)
{
  int perk_id = 0, class_id = 0, rank = 0;
  char line[MAX_INPUT_LENGTH + 1];
  struct char_perk_data *new_perk;

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d %d", &perk_id, &class_id, &rank);
    if (perk_id > 0 && rank > 0)
    {
      /* Directly create the perk entry without deducting points */
      CREATE(new_perk, struct char_perk_data, 1);
      new_perk->perk_id = perk_id;
      new_perk->perk_class = class_id;
      new_perk->current_rank = rank;
      new_perk->next = ch->player_specials->saved.perks;
      ch->player_specials->saved.perks = new_perk;
    }
  } while (perk_id > 0);
}

/* Load character's perk points per class */
static void load_perk_points(FILE *fl, struct char_data *ch)
{
  int cls = 0, pts = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &cls, &pts);
    if (cls >= 0 && cls < NUM_CLASSES)
      ch->player_specials->saved.perk_points[cls] = pts;
  } while (cls >= 0);
}

/* Load character's perk toggle bitfield */
static void load_perk_toggles(FILE *fl, struct char_data *ch)
{
  char line[MAX_INPUT_LENGTH + 1];
  int i;
  unsigned int value;

  /* Initialize all toggles to 0 */
  memset(ch->player_specials->saved.perk_toggles, 0, 32);

  get_line(fl, line);

  /* Parse hex string (64 hex chars, 2 per byte) */
  if (strlen(line) >= 64)
  {
    /* Read each pair of hex digits as a byte */
    for (i = 0; i < 32; i++)
    {
      if (sscanf(line + (i * 2), "%2x", &value) == 1)
      {
        ch->player_specials->saved.perk_toggles[i] = (byte)value;
      }
    }
  }
}

/* load_affects function now handles both 32-bit and
   128-bit affect bitvectors for backward compatibility */
static void load_affects(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0, num3 = 0, num4 = 0, num5 = 0, num6 = 0, num7 = 0, num8 = 0, num9 = 0, i,
      n_vars, num10, num11, num12, num13, num14, num15;
  char line[MAX_INPUT_LENGTH + 1];
  struct affected_type af;
  long long legendary_expiry=0,epic_baseline=0,epic_serial=0;
  long epic_source=0;int epic_cl=0,epic_ward=0,epic_dc=0,epic_type=0,epic_flags=0;

  i = 0;
  do
  {
    new_affect(&af);legendary_expiry=epic_baseline=epic_serial=0;epic_source=0;epic_cl=epic_ward=epic_dc=epic_type=epic_flags=0;
    if(!get_line(fl, line))break;
    n_vars =
        sscanf(line, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %lld %ld %d %d %d %d %d %lld %lld", &num, &num2, &num3, &num4,
               &num5, &num6, &num7, &num8, &num9, &num10, &num11, &num12, &num13, &num14, &num15,&legendary_expiry,&epic_source,&epic_cl,&epic_ward,&epic_dc,&epic_type,&epic_flags,&epic_baseline,&epic_serial);
    if (num > 0)
    {
      af.spell = num;
      af.duration = num2;
      af.modifier = num3;
      af.location = num4;
      if (n_vars >= 14)
      { /* Version with bonus type! */
        af.bitvector[0] = num5;
        af.bitvector[1] = num6;
        af.bitvector[2] = num7;
        af.bitvector[3] = num8;
        af.bonus_type = num9;
        af.specific = num10;
        af.bitvector2[0] = num11;
        af.bitvector2[1] = num12;
        af.bitvector2[2] = num13;
        af.bitvector2[3] = num14;
      }
      if(n_vars>=15)af.legendary_flags=num15;
      if(n_vars>=16&&legendary_expiry>0)af.legendary_expiry=legendary_expiry;
      if(n_vars>=24) af.epic_cast_serial=epic_serial;
      if(n_vars>=23) {
        af.epic_source=MAX(0,epic_source);af.epic_cl=MAX(0,epic_cl);af.epic_ward=epic_ward==4?4:0;
        af.epic_save_dc=MAX(0,epic_dc);af.epic_save_type=epic_type;af.epic_flags=epic_flags;af.epic_baseline=epic_baseline;
      }
      if (n_vars == 10)
      { /* Version with bonus type! */
        af.bitvector[0] = num5;
        af.bitvector[1] = num6;
        af.bitvector[2] = num7;
        af.bitvector[3] = num8;
        af.bonus_type = num9;
        af.specific = num10;
      }
      else if (n_vars == 9)
      { /* Version with bonus type! */
        af.bitvector[0] = num5;
        af.bitvector[1] = num6;
        af.bitvector[2] = num7;
        af.bitvector[3] = num8;
        af.bonus_type = num9;
      }
      else if (n_vars == 8)
      { /* New 128-bit version */
        af.bitvector[0] = num5;
        af.bitvector[1] = num6;
        af.bitvector[2] = num7;
        af.bitvector[3] = num8;
      }
      else if (n_vars == 7)
      { /* New 128-bit version */
        af.bitvector[0] = num5;
        af.bitvector[1] = num6;
        af.bitvector[2] = num7;
      }
      else if (n_vars == 5)
      {                                        /* Old 32-bit conversion version */
        if (num5 > 0 && num5 <= NUM_AFF_FLAGS) /* Ignore invalid values */
          SET_BIT_AR(af.bitvector, num5);
      }
      else if(n_vars<14)
      {
        log("SYSERR: Invalid affects in pfile (%s), expecting 5, 8, 9 values, got %d", GET_NAME(ch),
            n_vars);
      }
      if(!af.legendary_expiry||af.legendary_expiry>(int64_t)time(NULL))affect_to_char(ch, &af);
      i++;
    }
  } while (num != 0);
}

/* praytimes loading isn't a loop, so has to be manually changed if you
   change NUM_CASTERS! */
static void load_praytimes(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0, num3 = 0, num4 = 0, num5 = 0, num6 = 0, num7 = 0, num8 = 0;
  int counter = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    num2 = 0;
    num3 = 0;
    num4 = 0;
    num5 = 0;
    num6 = 0;
    num7 = 0;
    num8 = 0;
    get_line(fl, line);

    sscanf(line, "%d %d %d %d %d %d %d %d", &num, &num2, &num3, &num4, &num5, &num6, &num7, &num8);
    if (num != -1)
    {
      PREP_TIME(ch, num, 0) = num2;
      PREP_TIME(ch, num, 1) = num3;
      PREP_TIME(ch, num, 2) = num4;
      PREP_TIME(ch, num, 3) = num5;
      PREP_TIME(ch, num, 4) = num6;
      PREP_TIME(ch, num, 5) = num7;
      PREP_TIME(ch, num, 6) = num8;
    }
    counter++;
  } while (counter < MAX_MEM && num != -1);
}

/* prayed loading isn't a loop, so has to be manually changed if you
   change NUM_CASTERS! */
static void load_prayed_metamagic(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0, num3 = 0, num4 = 0, num5 = 0, num6 = 0, num7 = 0, num8 = 0;
  int counter = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    num2 = 0;
    num3 = 0;
    num4 = 0;
    num5 = 0;
    num6 = 0;
    num7 = 0;
    num8 = 0;
    get_line(fl, line);
    sscanf(line, "%d %d %d %d %d %d %d %d", &num, &num2, &num3, &num4, &num5, &num6, &num7, &num8);
    if (num != -1)
    {
      PREPARED_SPELLS(ch, num, 0).metamagic = num2;
      PREPARED_SPELLS(ch, num, 1).metamagic = num3;
      PREPARED_SPELLS(ch, num, 2).metamagic = num4;
      PREPARED_SPELLS(ch, num, 3).metamagic = num5;
      PREPARED_SPELLS(ch, num, 4).metamagic = num6;
      PREPARED_SPELLS(ch, num, 5).metamagic = num7;
      PREPARED_SPELLS(ch, num, 6).metamagic = num8;
    }
    counter++;
  } while (counter < MAX_MEM && num != -1);
}

/* prayed loading isn't a loop, so has to be manually changed if you
   change NUM_CASTERS! */
static void load_prayed(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0, num3 = 0, num4 = 0, num5 = 0, num6 = 0, num7 = 0, num8 = 0;
  int counter = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    num2 = 0;
    num3 = 0;
    num4 = 0;
    num5 = 0;
    num6 = 0;
    num7 = 0;
    num8 = 0;
    get_line(fl, line);
    sscanf(line, "%d %d %d %d %d %d %d %d", &num, &num2, &num3, &num4, &num5, &num6, &num7, &num8);
    if (num != -1)
    {
      PREPARED_SPELLS(ch, num, 0).spell = num2;
      PREPARED_SPELLS(ch, num, 1).spell = num3;
      PREPARED_SPELLS(ch, num, 2).spell = num4;
      PREPARED_SPELLS(ch, num, 3).spell = num5;
      PREPARED_SPELLS(ch, num, 4).spell = num6;
      PREPARED_SPELLS(ch, num, 5).spell = num7;
      PREPARED_SPELLS(ch, num, 6).spell = num8;
    }
    counter++;
  } while (counter < MAX_MEM && num != -1);
}

/* praying loading isn't a loop, so has to be manually changed if you
   change NUM_CASTERS! */
static void load_praying(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0, num3 = 0, num4 = 0, num5 = 0, num6 = 0, num7 = 0, num8 = 0;
  char line[MAX_INPUT_LENGTH + 1];
  int counter = 0;

  do
  {
    num2 = 0;
    num3 = 0;
    num4 = 0;
    num5 = 0;
    num6 = 0;
    num7 = 0;
    num8 = 0;
    get_line(fl, line);
    sscanf(line, "%d %d %d %d %d %d %d %d", &num, &num2, &num3, &num4, &num5, &num6, &num7, &num8);
    if (num != -1)
    {
      if (num2 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 0).spell = num2;
      if (num3 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 1).spell = num3;
      if (num4 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 2).spell = num4;
      if (num5 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 3).spell = num5;
      if (num6 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 4).spell = num6;
      if (num7 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 5).spell = num7;
      if (num8 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 6).spell = num8;
    }
    counter++;
  } while (num != -1 && counter < MAX_MEM);
}

/* praying loading isn't a loop, so has to be manually changed if you
   change NUM_CASTERS! */
static void load_praying_metamagic(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0, num3 = 0, num4 = 0, num5 = 0, num6 = 0, num7 = 0, num8 = 0;
  char line[MAX_INPUT_LENGTH + 1];
  int counter = 0;

  do
  {
    num2 = 0;
    num3 = 0;
    num4 = 0;
    num5 = 0;
    num6 = 0;
    num7 = 0;
    num8 = 0;
    get_line(fl, line);
    sscanf(line, "%d %d %d %d %d %d %d %d", &num, &num2, &num3, &num4, &num5, &num6, &num7, &num8);
    if (num != -1)
    {
      if (num2 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 0).metamagic = num2;
      if (num3 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 1).metamagic = num3;
      if (num4 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 2).metamagic = num4;
      if (num5 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 3).metamagic = num5;
      if (num6 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 4).metamagic = num6;
      if (num7 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 5).metamagic = num7;
      if (num8 < MAX_SPELLS)
        PREPARATION_QUEUE(ch, num, 6).metamagic = num8;
    }
    counter++;
  } while (num != -1 && counter < MAX_MEM);
}

static void load_class_level(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != -1)
      CLASS_LEVEL(ch, num) = num2;
  } while (num != -1);
}

static void load_coord_location(FILE *fl, struct char_data *ch)
{
  char line[MAX_INPUT_LENGTH + 1];

  get_line(fl, line);
  sscanf(line, "%d %d", ch->coords, ch->coords + 1);
}

static void load_warding(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != -1)
      GET_WARDING(ch, num) = num2;
  } while (num != -1);
}

static void load_spec_abil(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != -1)
      GET_SPEC_ABIL(ch, num) = num2;
  } while (num != -1);
}

static void load_mercies(FILE *fl, struct char_data *ch)
{
  int num = 0, i = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d", &num);
    if (num != -1)
    {
      KNOWS_MERCY(ch, i) = num;
      i++;
    }
  } while (num != -1);
}

static void load_failed_dialogue_quests(FILE *fl, struct char_data *ch)
{
  int num = 0, i = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d", &num);
    if (num != -1)
    {
      ch->player_specials->saved.failed_dialogue_quests[i] = num;
      i++;
    }
  } while (num != -1);
}

static void load_cruelties(FILE *fl, struct char_data *ch)
{
  int num = 0, i = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d", &num);
    if (num != -1)
    {
      KNOWS_CRUELTY(ch, i) = num;
      i++;
    }
  } while (num != -1);
}

static void load_languages(FILE *fl, struct char_data *ch)
{
  int num = 0, i = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d", &num);
    if (num != -1)
    {
      ch->player_specials->saved.languages_known[i] = num;
      i++;
    }
  } while (num != -1);
}

static void load_discoveries(FILE *fl, struct char_data *ch)
{
  int num = 0, i = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d", &num);
    if (num != -1)
    {
      KNOWS_DISCOVERY(ch, i) = num;
      i++;
    }
  } while (num != -1);
}

static void load_loremaster_int_array(FILE *fl, int *array, int max)
{
  int num = 0, i = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d", &num);
    if (num != -1)
    {
      if (i < max)
        array[i] = num;
      i++;
    }
  } while (num != -1);
}

static void load_judgements(FILE *fl, struct char_data *ch)
{
  int num = 0, i = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d", &num);
    if (num != -1)
    {
      IS_JUDGEMENT_ACTIVE(ch, i) = num;
      i++;
    }
  } while (num != -1);
}

static void load_bombs(FILE *fl, struct char_data *ch)
{
  int num = 0;
  char line[MAX_INPUT_LENGTH + 1];

  int i = 0;

  do
  {
    get_line(fl, line);
    sscanf(line, "%d", &num);
    if (num != -1)
      GET_BOMB(ch, i) = num;
    i++;
  } while (num != -1);
}

static void load_craft_mats_onhand(FILE *fl, struct char_data *ch)
{
  int num = 0;
  char line[MAX_INPUT_LENGTH + 1];

  int i = 0;

  /* Old files end after the original 40 materials. New IDs append without
   * shifting those balances; consume unknown future IDs without overrunning.
   */
  while (get_line(fl, line))
  {
    if (sscanf(line, "%d", &num) != 1)
      continue;
    if (num == -1)
      break;
    if (i < NUM_CRAFT_MATS)
      GET_CRAFT_MAT(ch, i) = MAX(0, num);
    i++;
  }
}

static void load_favored_enemy(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != -1)
      GET_FAVORED_ENEMY(ch, num) = num2;
  } while (num != -1);
}

static void load_favored_terrains(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != -1 && num >= 0 && num < MAX_ENEMIES)
      GET_FAVORED_TERRAINS(ch, num) = num2;
  } while (num != -1);
}

// static void load_potions(FILE *fl, struct char_data *ch)
// {
//   int num = 0, num2 = 0;
//   char line[MAX_INPUT_LENGTH + 1];

//   do
//   {
//     get_line(fl, line);
//     sscanf(line, "%d %d", &num, &num2);
//     if (num != 0)
//       STORED_POTIONS(ch, num) = num2;
//   } while (num != -1);
// }

/* Legacy Buff records become list 1. Check the sentinel before indexing. */
static void load_buffs(FILE *fl, struct char_data *ch)
{
  int slot, spell, augment, stat;
  char line[MAX_INPUT_LENGTH + 1];

  while (get_line(fl, line))
  {
    stat = 0;
    if (sscanf(line, "%d %d %d %d", &slot, &spell, &augment, &stat) < 3)
      continue;
    if (slot == -1)
      break;
    if (slot < 0 || slot >= MAX_BUFFS || (spell && !is_spell_or_power(spell)))
      continue;
    GET_BUFF(ch, slot, 0) = spell;
    GET_BUFF(ch, slot, 1) = MAX(0, augment);
    GET_BUFF(ch, slot, 2) = buff_stat_name(stat) ? stat : 0;
  }
}

static void load_buff_lists(FILE *fl, struct char_data *ch)
{
  int list, slot, spell, augment, stat;
  char line[MAX_INPUT_LENGTH + 1];

  while (get_line(fl, line))
  {
    stat = 0;
    if (sscanf(line, "%d %d %d %d %d", &list, &slot, &spell, &augment, &stat) < 4)
      continue;
    if (list == -1)
      break;
    if (list < 1 || list >= MAX_BUFF_LISTS || slot < 0 || slot >= MAX_BUFFS ||
        (spell && !is_spell_or_power(spell)))
      continue;
    GET_BUFF_IN_LIST(ch, list, slot, 0) = spell;
    GET_BUFF_IN_LIST(ch, list, slot, 1) = MAX(0, augment);
    GET_BUFF_IN_LIST(ch, list, slot, 2) = buff_stat_name(stat) ? stat : 0;
  }
}

static void load_scrolls(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != 0)
      STORED_SCROLLS(ch, num) = num2;
  } while (num != -1);
}

static void load_wands(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != 0)
      STORED_WANDS(ch, num) = num2;
  } while (num != -1);
}

static void load_staves(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != 0)
      STORED_STAVES(ch, num) = num2;
  } while (num != -1);
}

static void load_abilities(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != 0)
      GET_ABILITY(ch, num) = num2;
  } while (num != 0);
}

static void load_ability_exp(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != 0)
      GET_CRAFT_SKILL_EXP(ch, num) = num2;
  } while (num != 0);
}

static void load_devices(FILE *fl, struct char_data *ch)
{
  int num_inventions = 0;
  int inv_idx = 0;
  int j = 0;
  char line[MAX_INPUT_LENGTH + 1];
  char pre_line[MAX_INPUT_LENGTH + 1];
  int has_pre_line = 0;

  /* Read number of inventions */
  get_line(fl, line);
  sscanf(line, "%d", &num_inventions);

  ch->player_specials->saved.num_inventions = num_inventions;

  /* Read each invention */
  for (j = 0; j < num_inventions && j < MAX_PLAYER_INVENTIONS; j++)
  {
    struct player_invention *inv = &ch->player_specials->saved.inventions[j];
    int spell_idx = 0;

    /* Read invention index */
    if (has_pre_line)
    {
      strncpy(line, pre_line, sizeof(line) - 1);
      line[sizeof(line) - 1] = '\0';
      has_pre_line = 0;
    }
    else
    {
      get_line(fl, line);
    }
    sscanf(line, "%d", &inv_idx);

    /* Read keywords */
    get_line(fl, inv->keywords);

    /* Read short description */
    get_line(fl, inv->short_description);

    /* Read long description */
    get_line(fl, inv->long_description);

    /* Read num_spells, duration, reliability, and optionally uses/cooldowns */
    get_line(fl, line);
    long cooldown_long = 0;
    long disabled_long = 0;
    int scanned = sscanf(line, "%d %d %d %d %ld %ld", &inv->num_spells, &inv->duration,
               &inv->reliability, &inv->uses, &cooldown_long, &disabled_long);

    /* Handle backward compatibility - if only 3 values were read, initialize new fields */
    if (scanned < 4)
    {
      inv->uses = 0;             /* Default to no uses */
      inv->cooldown_expires = 0; /* Default to no cooldown */
      inv->disabled_until = 0;
    }
    else if (scanned < 5)
    {
      inv->cooldown_expires = 0; /* Default to no cooldown if uses was read but not cooldown */
      inv->disabled_until = 0;
    }
    else
    {
      inv->cooldown_expires = (time_t)cooldown_long;
      inv->disabled_until = (scanned >= 6) ? (time_t)disabled_long : 0;
    }

    /* Read spell effects */
    for (spell_idx = 0; spell_idx < MAX_INVENTION_SPELLS; spell_idx++)
    {
      get_line(fl, line);
      sscanf(line, "%d", &inv->spell_effects[spell_idx]);
      /* Stop reading if we hit -1 */
      if (inv->spell_effects[spell_idx] == -1)
        inv->spell_effects[spell_idx] = 0; /* Reset invalid spells to 0 */
    }

    /* Attempt to read optional chosen levels block marked by 'Lvls:' */
    get_line(fl, line);
    if (strncmp(line, "Lvls:", 5) == 0)
    {
      for (spell_idx = 0; spell_idx < MAX_INVENTION_SPELLS; spell_idx++)
      {
        get_line(fl, line);
        sscanf(line, "%d", &inv->spell_levels[spell_idx]);
        if (inv->spell_levels[spell_idx] < 0)
          inv->spell_levels[spell_idx] = 0;
      }
    }
    else
    {
      /* No levels section in save; use default 0s and stash pre-read line for next loop/terminator */
      for (spell_idx = 0; spell_idx < MAX_INVENTION_SPELLS; spell_idx++)
        inv->spell_levels[spell_idx] = 0;
      strlcpy(pre_line, line, sizeof(pre_line));
      has_pre_line = 1;
    }
  }

  /* Read terminator if not already pre-read */
  if (!has_pre_line)
  {
    get_line(fl, line);
  }
  else
  {
    /* consume pre-read terminator by clearing flag */
    has_pre_line = 0;
  }
}

static void load_skills(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0, counter = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != 0)
    {
      /* this is a hack since we moved the skill numbering */
      if (num < START_SKILLS)
        num += 1600;

      if (counter >= (MAX_SKILLS + 1))
        ;
      else
      {
        GET_SKILL(ch, num) = num2;
      }
      /* end hack */

      counter++;
    }
  } while (num != 0 && counter < MAX_SKILLS);
}

void load_feats(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != 0)
      SET_FEAT(ch, num, num2);
  } while (num != 0);
}

void load_evolutions(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != 0)
      HAS_REAL_EVOLUTION(ch, num) = num2;
  } while (num != 0);
}

void load_temp_evolutions(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != 0)
      HAS_TEMP_EVOLUTION(ch, num) = num2;
  } while (num != 0);
}

void load_known_evolutions(FILE *fl, struct char_data *ch)
{
  int num = 0, num2 = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d", &num, &num2);
    if (num != 0)
      KNOWS_EVOLUTION(ch, num) = num2;
  } while (num != 0);
}

void load_class_feat_points(FILE *fl, struct char_data *ch)
{
  int cls = 0, pts = 0, num_fields = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);

    if ((num_fields = sscanf(line, "%d %d", &cls, &pts)) == 1)
      return;
    GET_CLASS_FEATS(ch, cls) = pts;
  } while (1);
}

void load_epic_class_feat_points(FILE *fl, struct char_data *ch)
{
  int cls = 0, pts = 0, num_fields = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);

    if ((num_fields = sscanf(line, "%d %d", &cls, &pts)) == 1)
      return;
    GET_EPIC_CLASS_FEATS(ch, cls) = pts;
  } while (1);
}

/* if NUM_SKFEATS changes, this must be modified manually */
void load_skill_focus(FILE *fl, struct char_data *ch)
{
  int skfeat = 0, skill = 0, skfeat_epic = 0;
  char line[MAX_INPUT_LENGTH + 1];

  do
  {
    get_line(fl, line);
    sscanf(line, "%d %d %d", &skill, &skfeat, &skfeat_epic);
    if (skill != -1)
    {
      ch->player_specials->saved.skill_focus[skill][0] = skfeat;
      ch->player_specials->saved.skill_focus[skill][1] = skfeat_epic;
    }
  } while (skill != -1);
}

static void load_events(FILE *fl, struct char_data *ch)
{
  int num = 0;
  long num2 = 0;
  int num3 = 0;
  char line[MAX_INPUT_LENGTH + 1];
  char uses[SMALL_STRING];

  do
  {
    get_line(fl, line);
    if (sscanf(line, "%d %ld %d", &num, &num2, &num3) == 2)
    {
      if (num != -1)
        attach_mud_event(new_mud_event(num, ch, NULL), num2);
    }
    else
    {
      if (num != -1)
      {
        snprintf(uses, sizeof(uses), "uses:%d", num3);
        attach_mud_event(new_mud_event(num, ch, uses), num2);
      }
    }
  } while (num != -1);
}

void load_quests(FILE *fl, struct char_data *ch)
{
  int num = NOTHING;
  char line[MAX_INPUT_LENGTH + 1];
  long line_pos = 0;

  while ((line_pos = ftell(fl)) >= 0 && get_line(fl, line))
  {
    if (sscanf(line, "%d", &num) != 1)
    {
      fseek(fl, line_pos, SEEK_SET);
      break;
    }

    if (num == NOTHING)
      continue;

    add_completed_quest(ch, num);
  }
}

/* Load introduction list */
static void load_introductions(FILE *fl, struct char_data *ch)
{
  char line[MAX_INPUT_LENGTH + 1];
  int i = 0;
  long test_num;

  /* Initialize all slots to NULL first */
  for (i = 0; i < MAX_INTROS; i++)
    ch->player_specials->saved.intro_list[i] = NULL;

  i = 0;

  /* Read first line to detect format */
  if (!get_line(fl, line) || !strcmp(line, "~"))
    return;

  /* Check if this is old numeric format by testing first line */
  if (sscanf(line, "%ld", &test_num) == 1 && strlen(line) < 10)
  {
    /* Keep reading and discarding old format data */
    while (get_line(fl, line))
    {
      /* Stop when we hit NOTHING (-1) or a non-numeric line */
      if (sscanf(line, "%ld", &test_num) != 1 || test_num == -1 || test_num == NOTHING)
        break;
    }
    /* Old format data has been skipped, intro list remains empty */
    return;
  }

  /* New format - process the first line we already read */
  if (strcmp(line, "~") != 0 && *line)
  {
    ch->player_specials->saved.intro_list[i] = strdup(line);
    i++;
  }

  /* Consume the terminator even when all introduction slots are occupied. */
  while (get_line(fl, line))
  {
    if (strcmp(line, "~") == 0)
      break;

    if (*line && i < MAX_INTROS)
    {
      ch->player_specials->saved.intro_list[i] = strdup(line);
      i++;
    }
  }
}

static void load_HMVS(struct char_data *ch, const char *line, int mode)
{
  int num = 0, num2 = 0;

  sscanf(line, "%d/%d", &num, &num2);

  switch (mode)
  {
  case LOAD_HIT:
    GET_HIT(ch) = num;
    GET_REAL_MAX_HIT(ch) = num2;
    break;

  case LOAD_PSP:
    GET_PSP(ch) = num;
    GET_REAL_MAX_PSP(ch) = num2;
    break;

  case LOAD_MOVE:
    GET_MOVE(ch) = num;
    GET_REAL_MAX_MOVE(ch) = num2;
    break;

  case LOAD_STRENGTH:
    GET_REAL_STR(ch) = num;
    ch->real_abils.str_add = num2;
    break;
  }
}

static void write_aliases_ascii(FILE *file, struct char_data *ch)
{
  struct alias_data *temp;
  int count = 0;

  if (GET_ALIASES(ch) == NULL)
    return;

  for (temp = GET_ALIASES(ch); temp; temp = temp->next)
  {
    if (temp->alias && *temp->alias && temp->replacement)
      count++;
  }

  if (count == 0)
    return;

  fprintf(file, "Alis: %d\n", count);

  for (temp = GET_ALIASES(ch); temp; temp = temp->next)
  {
    if (!temp->alias || !*temp->alias || !temp->replacement)
      continue;

    fprintf(file,
            " %s\n" /* Alias: prepend a space in order to avoid issues with aliases beginning
                           * with * (get_line treats lines beginning with * as comments and ignores them */
            "%s\n"  /* Replacement: always prepended with a space in memory anyway */
            "%d\n", /* Type */
            temp->alias, temp->replacement, temp->type);
  }
}

static void read_aliases_ascii(FILE *file, struct char_data *ch, int count)
{
  int i;

  if (count <= 0)
  {
    GET_ALIASES(ch) = NULL;
    return; /* No aliases in the list. */
  }

  /* This code goes both ways for the old format (where alias and replacement start at the
   * first character on the line) and the new (where they are prepended by a space in order
   * to avoid the possibility of a * at the start of the line */
  for (i = 0; i < count; i++)
  {
    char abuf[MAX_INPUT_LENGTH + 1] = {'\0'};
    char rbuf[MAX_INPUT_LENGTH + 1] = {'\0'};
    char tbuf[MAX_INPUT_LENGTH] = {'\0'};

    /* Read the aliased command. Abort cleanly if the alias block is truncated. */
    if (!get_line(file, abuf))
    {
      log("SYSERR: Truncated alias data while reading alias %d/%d for %s.", i + 1, count,
          GET_NAME(ch) ? GET_NAME(ch) : "<unnamed>");
      break;
    }

    /* Read the replacement. This needs to have a space prepended before placing in
     * the in-memory struct. The space may be there already, but we can't be certain! */
    rbuf[0] = ' ';
    if (!get_line(file, rbuf + 1))
    {
      log("SYSERR: Truncated alias replacement while reading alias %d/%d for %s.", i + 1,
          count, GET_NAME(ch) ? GET_NAME(ch) : "<unnamed>");
      break;
    }

    /* read the type */
    if (!get_line(file, tbuf))
    {
      log("SYSERR: Truncated alias type while reading alias %d/%d for %s.", i + 1, count,
          GET_NAME(ch) ? GET_NAME(ch) : "<unnamed>");
      break;
    }

    if (abuf[0] && rbuf[1] && *tbuf)
    {
      struct alias_data *temp;
      CREATE(temp, struct alias_data, 1);
      temp->alias = strdup(abuf[0] == ' ' ? abuf + 1 : abuf);
      temp->replacement = strdup(rbuf[1] == ' ' ? rbuf + 1 : rbuf);
      temp->type = atoi(tbuf);
      temp->next = GET_ALIASES(ch);
      GET_ALIASES(ch) = temp;
    }
  }
}

void update_player_last_on(void)
{
  struct descriptor_data *d = NULL;
  struct char_data *ch = NULL;
  char buf[2048]; /* For MySQL insert. */
  char char_info[1000];
  char classes_list[MAX_INPUT_LENGTH] = {'\0'};
  size_t len = 0;
  int class_len = 0;

  for (d = descriptor_list; d; d = d->next)
  {
    if (!d || !d->character)
      continue;

    ch = d->character;

    len = 0;

    if (GET_LEVEL(ch) < LVL_IMMORT)
    {
      int inc, classCount = 0;
      len += snprintf(classes_list + len, sizeof(classes_list) - len, "[%2d %4s ", GET_LEVEL(ch),
                      RACE_ABBR_REAL(ch));
      for (inc = 0; inc < MAX_CLASSES; inc++)
      {
        if (CLASS_LEVEL(ch, inc))
        {
          if (classCount)
            len += snprintf(classes_list + len, sizeof(classes_list) - len, "|");
          len += snprintf(classes_list + len, sizeof(classes_list) - len, "%s", CLSLIST_ABBRV(inc));
          classCount++;
        }
      }
      class_len = strlen(classes_list) - count_color_chars(classes_list);
      while (class_len < 11)
      {
        len += snprintf(classes_list + len, sizeof(classes_list) - len, " ");
        class_len++;
      }
      snprintf(char_info, sizeof(char_info), "%s]", classes_list);
    }
    else
    {
      snprintf(char_info, sizeof(char_info), "[%2d %s] ", GET_LEVEL(ch), GET_IMM_TITLE(ch));
    }

    char *escaped_char_info = mysql_escape_string_alloc(conn, char_info);
    char *escaped_name_update = mysql_escape_string_alloc(conn, GET_NAME(d->character));
    if (!escaped_char_info || !escaped_name_update)
    {
      log("SYSERR: Failed to escape strings in save_char mysql update");
      if (escaped_char_info)
        free(escaped_char_info);
      if (escaped_name_update)
        free(escaped_name_update);
    }
    else
    {
      snprintf(buf, sizeof(buf),
               "UPDATE player_data SET last_online = NOW(), character_info='%s' WHERE name = '%s';",
               escaped_char_info, escaped_name_update);
      free(escaped_char_info);
      free(escaped_name_update);
      if (mysql_query(conn, buf))
      {
        /* Try without character_info column for compatibility */
        char *escaped_name_update2 = mysql_escape_string_alloc(conn, GET_NAME(d->character));
        if (!escaped_name_update2)
        {
          log("SYSERR: Failed to escape character name in save_char mysql fallback");
        }
        else
        {
          snprintf(buf, sizeof(buf),
                   "UPDATE player_data SET last_online = NOW() WHERE name = '%s';",
                   escaped_name_update2);
          free(escaped_name_update2);
          if (mysql_query(conn, buf))
          {
            log("SYSERR: Unable to UPDATE last_online for %s on PLAYER_DATA: %s",
                GET_NAME(d->character), mysql_error(conn));
          }
        }
      }
    }
  }
}

bool valid_pet_name(char *name)
{
  if (strstr(name, ";") || strstr(name, "\""))
    return false;
  return true;
}

static bool persist_char_pets_returning(struct char_data *ch, struct char_data *returning)
{
  if (!ch || IS_NPC(ch) || ch->player_specials->pet_restore_failed)
    return FALSE;

  struct follow_type *f = NULL;
  struct char_data *tch = NULL;
  char query[MAX_STRING_LENGTH] = {'\0'};
  char query2[MAX_STRING_LENGTH] = {'\0'};
  char query3[MAX_STRING_LENGTH] = {'\0'};
  char finalQuery[2 * MAX_STRING_LENGTH] = {'\0'};
  char chname[MAX_STRING_LENGTH] = {'\0'};
  char *end = NULL, *end2 = NULL;

  snprintf(chname, sizeof(chname), "%s", GET_NAME(ch));

  /* Ensure database connection is active before save operations */
  if (!MYSQL_PING_CONN(conn))
  {
    log("SYSERR: %s: Database connection failed for player %s", __func__, GET_NAME(ch));
    return FALSE;
  }

  if (mysql_query(conn, "START TRANSACTION"))
    return FALSE;

  char del_buf[2048];
  /* Delete existing save data.  In the future may just flag these for deletion. */
  char *escaped_owner = mysql_escape_string_alloc(conn, GET_NAME(ch));
  if (!escaped_owner)
  {
    mysql_query(conn, "ROLLBACK");
    return FALSE;
  }
  snprintf(del_buf, sizeof(del_buf), "DELETE o FROM pet_save_objs o JOIN pet_data p ON o.pet_idnum = p.pet_data_id WHERE o.owner_name = '%s' AND p.pet_dead = 0;",
           escaped_owner);
  free(escaped_owner);
  if (mysql_query(conn, del_buf))
  {
    /* Table might not exist, continue anyway */
    log("SYSERR: Failed to save pet objects: %s", mysql_error(conn));
    mysql_query(conn, "ROLLBACK");
    return FALSE;
  }

  end = stpcpy(query, "DELETE FROM pet_data WHERE owner_name=");
  *end++ = '\'';
  end += mysql_real_escape_string(conn, end, chname, strlen(chname));
  *end++ = '\'';
  end = stpcpy(end, " AND pet_dead=0");
  *end++ = '\0';

  if (mysql_query(conn, query))
  {
    log("SYSERR: Unable to DELETE from pet_data: %s", mysql_error(conn));
    mysql_query(conn, "ROLLBACK");
    return FALSE;
  }

  for (f = ch->followers; f; f = f->next)
  {
    tch = f->follower;
    if (tch->destiny_summon_owner || !IS_NPC(tch) || (MOB_FLAGGED(tch, MOB_NOTDEADYET) && companion_training_kind(tch) == 4))
      continue;
    /* Temporary spell and psionic summons are fixed-level creations, not saved pets. */
    if (!is_persistent_pet(tch))
      continue;
    if (tch == returning)
    {
      struct obj_data *obj;
      int slot;
      for (slot = 0; slot < NUM_WEARS; slot++)
        if (GET_EQ(tch, slot) && !estate_queue_delivery(ch, GET_EQ(tch, slot), 0))
        {
          mysql_query(conn, "ROLLBACK");
          return FALSE;
        }
      for (obj = tch->carrying; obj; obj = obj->next_content)
        if (!estate_queue_delivery(ch, obj, 0))
        {
          mysql_query(conn, "ROLLBACK");
          return FALSE;
        }
      if (GET_GOLD(tch) && !estate_queue_money(GET_IDNUM(ch), -GET_GOLD(tch)))
      {
        mysql_query(conn, "ROLLBACK");
        return FALSE;
      }
      continue; /* Remove the old live-pet snapshot in the same transaction. */
    }
    if (!AFF_FLAGGED(tch, AFF_CHARM))
      continue;
    snprintf(query2, sizeof(query2),
             "INSERT INTO pet_data (pet_data_id, owner_name, pet_name, pet_sdesc, pet_ldesc, "
             "pet_ddesc, vnum, level, hp, max_hp, str, con, dex, ac, wis, cha, purge_mob_timer, purchased_pet, pet_experience, pet_hitroll, pet_damroll, pet_damnodice, pet_damsizedice, intel, pet_dead, pet_kind, pet_training_rank, pet_training_exp, pet_skill_health, pet_skill_attack, pet_skill_damage, pet_skill_armor, pet_skill_saves, pet_save_fort, pet_save_reflex, pet_save_will, pet_save_poison, pet_save_death, pet_gold, epic_doctrine, epic_expiry, epic_identity) VALUES(NULL,");

    end2 = stpcpy(query2,
                  "INSERT INTO pet_data (pet_data_id, owner_name, pet_name, pet_sdesc, pet_ldesc, "
                  "pet_ddesc, vnum, level, hp, max_hp, str, con, dex, ac, wis, cha, purge_mob_timer, purchased_pet, pet_experience, pet_hitroll, pet_damroll, pet_damnodice, pet_damsizedice, intel, pet_dead, pet_kind, pet_training_rank, pet_training_exp, pet_skill_health, pet_skill_attack, pet_skill_damage, pet_skill_armor, pet_skill_saves, pet_save_fort, pet_save_reflex, pet_save_will, pet_save_poison, pet_save_death, pet_gold, epic_doctrine, epic_expiry, epic_identity) VALUES(NULL,");
    *end2++ = '\'';
    end2 += mysql_real_escape_string(conn, end2, GET_NAME(ch), strlen(GET_NAME(ch)));
    *end2++ = '\'';
    *end2++ = ',';

    if (valid_pet_name(tch->player.name))
    {
      *end2++ = '\'';
      end2 += mysql_real_escape_string(conn, end2, tch->player.name, strlen(tch->player.name));
      *end2++ = '\'';
    }
    else
    {
      *end2++ = '\'';
      *end2++ = '\'';
    }
    *end2++ = ',';
    if (valid_pet_name(tch->player.short_descr))
    {
      *end2++ = '\'';
      end2 += mysql_real_escape_string(conn, end2, tch->player.short_descr,
                                       strlen(tch->player.short_descr));
      *end2++ = '\'';
    }
    else
    {
      *end2++ = '\'';
      *end2++ = '\'';
    }
    *end2++ = ',';
    if (valid_pet_name(tch->player.long_descr))
    {
      *end2++ = '\'';
      end2 += mysql_real_escape_string(conn, end2, tch->player.long_descr,
                                       strlen(tch->player.long_descr));
      *end2++ = '\'';
    }
    else
    {
      *end2++ = '\'';
      *end2++ = '\'';
    }
    *end2++ = ',';
    if (valid_pet_name(tch->player.description))
    {
      *end2++ = '\'';
      end2 += mysql_real_escape_string(conn, end2, tch->player.description,
                                       strlen(tch->player.description));
      *end2++ = '\'';
    }
    else
    {
      *end2++ = '\'';
      *end2++ = '\'';
    }
    *end2++ = ',';

    *end2++ = '\0';

    /* Get remaining timer from ePURGEMOB event if it exists */
    long purge_timer = 0;
    struct mud_event_data *pMudEvent = tch->mob_specials.purchased_pet ? NULL :
                                       char_has_mud_event(tch, ePURGEMOB);
    if (pMudEvent && pMudEvent->pEvent)
    {
      purge_timer = event_time(pMudEvent->pEvent);
      if (purge_timer < 0)
        purge_timer = 0;  /* Ensure non-negative */
    }

    snprintf(query3, sizeof(query3), "'%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%ld','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%d','%lld','%s')",
             GET_MOB_VNUM(tch), GET_LEVEL(tch), GET_HIT(tch), GET_REAL_MAX_HIT(tch),
             GET_REAL_STR(tch), GET_REAL_CON(tch), GET_REAL_DEX(tch), GET_REAL_AC(tch),
             GET_REAL_WIS(tch), GET_REAL_CHA(tch), purge_timer,
             tch->mob_specials.purchased_pet, tch->mob_specials.pet_experience,
             GET_REAL_HITROLL(tch), GET_REAL_DAMROLL(tch), tch->mob_specials.damnodice,
             tch->mob_specials.damsizedice, GET_REAL_INT(tch),
             is_revivable_pet(tch) && GET_POS(tch) == POS_DEAD,
             companion_training_kind(tch), tch->mob_specials.pet_training_rank,
             tch->mob_specials.pet_training_experience,
             tch->mob_specials.pet_training_skills[0], tch->mob_specials.pet_training_skills[1],
             tch->mob_specials.pet_training_skills[2], tch->mob_specials.pet_training_skills[3],
             tch->mob_specials.pet_training_skills[4],
             GET_REAL_SAVE(tch, SAVING_FORT), GET_REAL_SAVE(tch, SAVING_REFL),
             GET_REAL_SAVE(tch, SAVING_WILL), GET_REAL_SAVE(tch, SAVING_POISON), GET_REAL_SAVE(tch, SAVING_DEATH), MAX(0, GET_GOLD(tch)), tch->epic_summon_doctrine, (long long)tch->epic_summon_expiry, legendary_uuid_valid(tch->epic_pet_uuid)?tch->epic_pet_uuid:"");
    snprintf(finalQuery, sizeof(finalQuery), "%s%s", query2, query3);
    if (mysql_query(conn, finalQuery))
    {
      log("SYSERR: Unable to INSERT INTO pet_data: %s", mysql_error(conn));
      log("QUERY: %s", finalQuery);
      mysql_query(conn, "ROLLBACK");
      return FALSE;
    }
    long int insert_id = 0;
    insert_id = mysql_insert_id(conn);

    if (insert_id > 0 && !pet_save_objs(tch, ch, insert_id))
    {
      mysql_query(conn, "ROLLBACK");
      return FALSE;
    }
  }
  if (mysql_query(conn, "COMMIT"))
  {
    mysql_query(conn, "ROLLBACK");
    return FALSE;
  }
  return TRUE;
}

static bool persist_char_pets(struct char_data *ch)
{
  return persist_char_pets_returning(ch, NULL);
}

/* Commit saved-pet removal and owner deliveries together before destroying the
 * live source. A crash leaves either the original pet save or pending returns. */
bool return_eidolon_gear(struct char_data *pet)
{
  struct char_data *owner;
  int slot, has_items = FALSE;
  if (companion_training_kind(pet) != 4 || !(owner = pet->master) || IS_NPC(owner) ||
      GET_POS(pet) == POS_DEAD)
    return TRUE; /* Dead eidolons leave their belongings with the corpse. */
  for (slot = 0; slot < NUM_WEARS; slot++)
    if (GET_EQ(pet, slot)) has_items = TRUE;
  if (!has_items && !pet->carrying && !GET_GOLD(pet)) return TRUE;
  remember_eidolon_training(pet);
  if (!estate_init() || !persist_char_pets_returning(owner, pet))
  {
    send_to_char(owner, "Your eidolon's gear could not be returned safely. It has not been dismissed.\r\n");
    return FALSE;
  }
  for (slot = 0; slot < NUM_WEARS; slot++)
    if (GET_EQ(pet, slot)) extract_obj(unequip_char(pet, slot));
  while (pet->carrying) extract_obj(pet->carrying);
  GET_GOLD(pet) = 0;
  send_to_char(owner, "Your eidolon's equipment and belongings have been saved for return to you.\r\n");
  clan_delivery_recover(owner);
  estate_recover(owner);
  return TRUE;
}

bool return_all_eidolon_gear(struct char_data *owner)
{
  struct follow_type *f;
  if (!owner || IS_NPC(owner)) return TRUE;
  for (f = owner->followers; f; f = f->next)
    if (!return_eidolon_gear(f->follower)) return FALSE;
  return TRUE;
}

bool save_char_pets_checked(struct char_data *ch)
{
  struct follow_type *f;
  if (ch && !IS_NPC(ch))
    for (f = ch->followers; f; f = f->next)
    {
      remember_eidolon_training(f->follower);
      remember_called_training(f->follower);
    }
  return persist_char_pets(ch);
}

void save_char_pets(struct char_data *ch)
{
  if (!save_char_pets_checked(ch) && ch && !IS_NPC(ch))
    log("SYSERR: Companion save failed for %s", GET_NAME(ch));
}

bool archive_fallen_pet(struct char_data *pet)
{
  if (!is_revivable_pet(pet))
    return FALSE;
  remember_eidolon_training(pet);
  remember_called_training(pet);
  GET_POS(pet) = POS_DEAD;
  return persist_char_pets(pet->master);
}

static struct char_data *load_char_pets_filtered(struct char_data *ch, int revive_id)
{
  MYSQL_RES *result;
  MYSQL_ROW row;
  char query[1024];
  char buf[MAX_EXTRA_DESC];
  char desc1[MAX_STRING_LENGTH] = {'\0'};
  char desc2[MAX_STRING_LENGTH] = {'\0'};
  char desc3[MAX_STRING_LENGTH] = {'\0'};
  char desc4[MAX_STRING_LENGTH] = {'\0'};
  long int pet_idnum = 0;
  struct char_data *mob = NULL, *revived = NULL;
  bool restore_failed = FALSE;

  if (!ch)
    return NULL;

  /* Never let a later autosave replace records for pets that failed to load. */
  if (revive_id <= 0)
    ch->player_specials->pet_restore_failed = TRUE;

  if (IN_ROOM(ch) == NOWHERE)
    return NULL;

  /* Ensure database connection is active before load operations */
  if (!MYSQL_PING_CONN(conn))
  {
    log("SYSERR: %s: Database connection failed for player %s", __func__, GET_NAME(ch));
    return NULL;
  }

  char *escaped_name = mysql_escape_string_alloc(conn, GET_NAME(ch));
  if (!escaped_name)
  {
    log("SYSERR: Failed to escape player name in load_pet_data");
    return NULL;
  }
  snprintf(query, sizeof(query),
           "SELECT vnum, level, hp, max_hp, str, con, dex, ac, intel, wis, cha, pet_name, "
           "pet_sdesc, pet_ldesc, pet_ddesc, pet_data_id, COALESCE(purge_mob_timer, 0), purchased_pet, pet_experience, pet_hitroll, pet_damroll, pet_damnodice, pet_damsizedice, pet_kind, pet_training_rank, pet_training_exp, pet_skill_health, pet_skill_attack, pet_skill_damage, pet_skill_armor, pet_skill_saves, pet_save_fort, pet_save_reflex, pet_save_will, pet_save_poison, pet_save_death, pet_gold, epic_doctrine, COALESCE(epic_expiry,0), epic_identity FROM pet_data WHERE owner_name='%s' AND pet_dead=%d",
           escaped_name, revive_id > 0 ? 1 : 0);
  if (revive_id <= 0)
    snprintf(query + strlen(query), sizeof(query) - strlen(query),
             " AND (purchased_pet=1 OR pet_kind>0)");
  if (revive_id > 0)
    snprintf(query + strlen(query), sizeof(query) - strlen(query),
             " AND (purchased_pet=1 OR pet_kind IN (6,7,8)) AND pet_data_id=%d", revive_id);
  free(escaped_name);

  if (mysql_query(conn, query))
  {
    log("SYSERR: Unable to SELECT from pet_data: %s", mysql_error(conn));
  }

  if (!(result = mysql_store_result(conn)))
  {
    log("SYSERR: Unable to SELECT from pet_data: %s", mysql_error(conn));
    return NULL;
  }

  while ((row = mysql_fetch_row(result)))
  {
    int64_t legacy_expiry=0;
    if (revive_id <= 0 && !atoi(row[17]) &&
        EPIC_DESTINY(ch).migration_version == 1 && EPIC_DESTINY(ch).migration_race == RACE_VAMPIRE &&
        legacy_vampire_summon_limit(atoi(row[0])) &&
        !legacy_vampire_summon_expiry(conn,atol(row[15]),atoi(row[0]),atol(row[16]),time(NULL),&legacy_expiry))
    {
      log("SYSERR: Unable to checkpoint legacy summon expiry for %s",GET_NAME(ch));
      restore_failed=TRUE;
      continue;
    }
    mob = read_mobile(atoi(row[0]), VIRTUAL);
    if (!mob)
    {
      restore_failed = TRUE;
      continue;
    }
    if (revive_id > 0)
    {
      /* Claim this exact fallen record once; ordinary login never loads fallen pets. */
      snprintf(query, sizeof(query),
               "UPDATE pet_data SET pet_dead=0, hp=max_hp WHERE pet_data_id=%d AND pet_dead=1", revive_id);
      if (mysql_query(conn, query) || mysql_affected_rows(conn) != 1)
      {
        char_to_room(mob, IN_ROOM(ch));
        extract_char(mob);
        continue;
      }
      revived = mob;
    }
    if (isSummonMob(atoi(row[0])))
    {
      if (GET_LEVEL(mob) <= 10)
      {
        GET_HITROLL(mob) = GET_HITROLL(mob) * CONFIG_SUMMON_LEVEL_1_10_HIT_DAM / 100;
        GET_DAMROLL(mob) = GET_DAMROLL(mob) * CONFIG_SUMMON_LEVEL_1_10_HIT_DAM / 100;
        mob->mob_specials.damnodice =
            mob->mob_specials.damnodice * CONFIG_SUMMON_LEVEL_1_10_HIT_DAM / 100;
        mob->mob_specials.damsizedice =
            mob->mob_specials.damsizedice * CONFIG_SUMMON_LEVEL_1_10_HIT_DAM / 100;
      }
      else if (GET_LEVEL(mob) <= 20)
      {
        GET_HITROLL(mob) = GET_HITROLL(mob) * CONFIG_SUMMON_LEVEL_11_20_HIT_DAM / 100;
        GET_DAMROLL(mob) = GET_DAMROLL(mob) * CONFIG_SUMMON_LEVEL_11_20_HIT_DAM / 100;
        mob->mob_specials.damnodice =
            mob->mob_specials.damnodice * CONFIG_SUMMON_LEVEL_11_20_HIT_DAM / 100;
        mob->mob_specials.damsizedice =
            mob->mob_specials.damsizedice * CONFIG_SUMMON_LEVEL_11_20_HIT_DAM / 100;
      }
      else
      {
        GET_HITROLL(mob) = GET_HITROLL(mob) * CONFIG_SUMMON_LEVEL_21_30_HIT_DAM / 100;
        GET_DAMROLL(mob) = GET_DAMROLL(mob) * CONFIG_SUMMON_LEVEL_21_30_HIT_DAM / 100;
        mob->mob_specials.damnodice =
            mob->mob_specials.damnodice * CONFIG_SUMMON_LEVEL_21_30_HIT_DAM / 100;
        mob->mob_specials.damsizedice =
            mob->mob_specials.damsizedice * CONFIG_SUMMON_LEVEL_21_30_HIT_DAM / 100;
      }
    }
    log("Pet for %s: %s, loaded.", GET_NAME(ch), GET_NAME(mob));
    if (ZONE_FLAGGED(GET_ROOM_ZONE(IN_ROOM(ch)), ZONE_WILDERNESS))
    {
      X_LOC(mob) = world[IN_ROOM(ch)].coords[0];
      Y_LOC(mob) = world[IN_ROOM(ch)].coords[1];
    }
    char_to_room(mob, IN_ROOM(ch));
    IS_CARRYING_W(mob) = 0;
    IS_CARRYING_N(mob) = 0;
    SET_BIT_AR(AFF_FLAGS(mob), AFF_CHARM);
    GET_LEVEL(mob) = atoi(row[1]);
    autoroll_mob(mob, TRUE, TRUE);
    restore_crafted_golem_identity(mob);
    mob->mob_specials.purchased_pet = atoi(row[17]) != 0;
    mob->mob_specials.pet_experience = MAX(0, atoi(row[18]));
    GET_GOLD(mob) = LIMIT(atoi(row[36]), 0, MAX_GOLD);
    restore_companion_kind(mob, atoi(row[23]));
    mob->epic_summon_doctrine=LIMIT(atoi(row[37]),0,2);
    mob->epic_summon_expiry=legacy_expiry ? legacy_expiry : atoll(row[38]);
    if(legendary_uuid_valid(row[39])) strlcpy(mob->epic_pet_uuid,row[39],33);
    mob->mob_specials.pet_training_rank = LIMIT(atoi(row[24]), 0, PET_TRAINING_RANK_CAP);
    mob->mob_specials.pet_training_experience = MAX(0, atoi(row[25]));
    {
      int skill;
      for (skill = 0; skill < PET_TRAINING_SKILLS; skill++)
        mob->mob_specials.pet_training_skills[skill] = LIMIT(atoi(row[26 + skill]), 0, PET_TRAINING_SKILL_CAP);
      const int saves[] = {SAVING_FORT, SAVING_REFL, SAVING_WILL, SAVING_POISON, SAVING_DEATH};
      for (skill = 0; skill < NUM_OF_SAVING_THROWS; skill++)
        if (row[31 + skill])
          GET_REAL_SAVE(mob, saves[skill]) = LIMIT(atoi(row[31 + skill]), -32768, 32767);
    }
    if (mob->mob_specials.purchased_pet || atoi(row[23]) > 0)
    {
      GET_EXP(mob) = 0;
      GET_REAL_HITROLL(mob) = LIMIT(atoi(row[19]), -128, 127);
      GET_REAL_DAMROLL(mob) = LIMIT(atoi(row[20]), -128, 127);
      mob->mob_specials.damnodice = LIMIT(atoi(row[21]), 0, 127);
      mob->mob_specials.damsizedice = LIMIT(atoi(row[22]), 0, 127);
    }
    if (GET_MOB_VNUM(mob) == 10) // MOB_CLONE define from magic.c
    {
      mob->player.name = strdup(GET_NAME(ch));
      mob->player.short_descr = strdup(GET_NAME(ch));
    }
    if (row[11] && *row[11] && strcmp(row[11], mob->player.name))
    {
      /* Keep prototype aliases, including for old saves that stored the short description. */
      if (!strncmp(row[11], mob->player.name, strlen(mob->player.name)) &&
          (row[11][strlen(mob->player.name)] == '\0' ||
           isspace((unsigned char)row[11][strlen(mob->player.name)])))
        snprintf(desc1, sizeof(desc1), "%s", row[11]);
      else
        snprintf(desc1, sizeof(desc1), "%s %s", mob->player.name, row[11]);
      mob->player.name = strdup(desc1);
    }
    if (strlen(row[12]) > 0)
    {
      snprintf(desc2, sizeof(desc2), "%s", row[12]);
      mob->player.short_descr = strdup(desc2);
    }
    if (strlen(row[13]) > 0)
    {
      snprintf(desc3, sizeof(desc3), "%s", row[13]);
      mob->player.long_descr = strdup(desc3);
    }
    if (strlen(row[14]) > 0)
    {
      snprintf(desc4, sizeof(desc4), "%s", row[14]);
      mob->player.description = strdup(desc4);
    }
    if (atol(row[15]) > 0)
    {
      pet_idnum = atol(row[15]);
    }
    
    /* Restore ePURGEMOB event if timer was saved */
    long purge_timer = mob->mob_specials.purchased_pet ? 0 : atol(row[16]);
    if (!mob->mob_specials.purchased_pet && mob->epic_summon_expiry > 0) {
      int64_t remaining=mob->epic_summon_expiry-(int64_t)time(NULL);
      long expiry_pulses=remaining<=0 ? 1 : remaining>LONG_MAX/PASSES_PER_SEC ? LONG_MAX : (long)remaining*PASSES_PER_SEC;
      purge_timer=purge_timer>0 ? MIN(purge_timer,expiry_pulses) : expiry_pulses;
    }
    /* Migrated vampire summons keep no more than their destination lifetime.
     * Match dedicated prototypes rather than broad flags shared by other powers. */
    if (revive_id <= 0 && !mob->mob_specials.purchased_pet &&
        EPIC_DESTINY(ch).migration_version == 1 && EPIC_DESTINY(ch).migration_race == RACE_VAMPIRE)
    {
      int limit = legacy_vampire_summon_limit(GET_MOB_VNUM(mob));
      if (limit)
      {
        purge_timer = legacy_vampire_summon_pulses(GET_MOB_VNUM(mob),purge_timer);
        SET_BIT_AR(MOB_FLAGS(mob), limit == 600 ? MOB_VAMP_SPWN : MOB_C_O_T_N);
      }
    }
    if (!mob->mob_specials.purchased_pet && purge_timer > 0)
    {
      attach_mud_event(new_mud_event(ePURGEMOB, mob, NULL), purge_timer);
    }
    if (MOB_FLAGGED(mob, MOB_EIDOLON))
    {
      set_eidolon_descs(ch);
      assign_eidolon_evolutions(ch, mob, false);
      if (GET_EIDOLON_SHORT_DESCRIPTION(ch) && GET_EIDOLON_LONG_DESCRIPTION(ch))
      {
        snprintf(buf, sizeof(buf), "%s eidolon", GET_EIDOLON_SHORT_DESCRIPTION(ch));
        mob->player.name = strdup(buf);
        mob->player.short_descr = strdup(GET_EIDOLON_SHORT_DESCRIPTION(ch));
        mob->player.long_descr = strdup(GET_EIDOLON_LONG_DESCRIPTION(ch));

        snprintf(buf, sizeof(buf), "%s\n", GET_EIDOLON_LONG_DESCRIPTION(ch));
        mob->player.description = strdup(buf);
      }
    }
    GET_REAL_STR(mob) = MIN(100, atoi(row[4]));
    GET_REAL_CON(mob) = MIN(100, atoi(row[5]));
    GET_REAL_DEX(mob) = MIN(100, atoi(row[6]));
    GET_REAL_INT(mob) = MIN(100, atoi(row[8]));
    GET_REAL_WIS(mob) = MIN(100, atoi(row[9]));
    GET_REAL_CHA(mob) = MIN(100, atoi(row[10]));
    GET_REAL_AC(mob) = (mob->mob_specials.purchased_pet || companion_training_kind(mob)) ? LIMIT(atoi(row[7]), -32768, 32767) : MIN(100, atoi(row[7]));
    GET_REAL_MAX_HIT(mob) = atoi(row[3]);
    GET_HIT(mob) = revive_id > 0 ? GET_REAL_MAX_HIT(mob) : atoi(row[2]);
    /* Pet rows retain summon lifetime but not arbitrary spell affects. Reapply
     * planar bloodline arcana only to living conjured summons, not bought pets,
     * undead, clones or constructs. The owner's current bloodline powers are used. */
    if (purge_timer > 0 && isSummonMob(GET_MOB_VNUM(mob)) && !IS_UNDEAD(mob) && !IS_CONSTRUCT(mob))
      bloodline_summon_benefits(ch, mob, SPELL_SUMMON_CREATURE_1);
    if (revive_id > 0)
      GET_POS(mob) = POS_STANDING;
    affect_total(mob);
    if (revive_id > 0)
      GET_HIT(mob) = GET_MAX_HIT(mob);
    if (!pet_load_objs(mob, ch, pet_idnum))
    {
      restore_failed = TRUE;
      if (revive_id > 0)
      {
        snprintf(query, sizeof(query), "UPDATE pet_data SET pet_dead=1 WHERE pet_data_id=%d", revive_id);
        mysql_query(conn, query);
        revived = NULL;
      }
      extract_char(mob);
      send_to_char(ch, "Your pet's gear could not be restored safely. Its saved record has been retained.\r\n");
      continue;
    }
    if (revive_id <= 0)
      load_mtrigger(mob);
    add_follower(mob, ch);
    if (revive_id <= 0) epic_restore_ward(ch, mob);
    /* A later pet database checkpoint can be newer than the player file. */
    remember_eidolon_training(mob);
    restore_eidolon_training(ch, mob);
    remember_called_training(mob);
    restore_called_training(ch,mob);
    if (!GROUP(mob) && GROUP(ch) && GROUP_LEADER(GROUP(ch)) == ch)
      join_group(mob, GROUP(ch));
    act("$N appears beside you.", true, ch, 0, mob, TO_CHAR);
    act("$N appears beside $n.", true, ch, 0, mob, TO_ROOM);
  }

  mysql_free_result(result);
  if (revive_id <= 0)
    ch->player_specials->pet_restore_failed = restore_failed;
  return revived;
}

void load_char_pets(struct char_data *ch)
{
  load_char_pets_filtered(ch, 0);
}

/* Fallen purchased-pet records are owned by the player and never loaded automatically. */
void purchased_pet_revival(struct char_data *ch, const char *id_arg)
{
  MYSQL_RES *result;
  MYSQL_ROW row;
  char query[1024], *escaped, *end;
  long id = 0;
  int level, cost, vnum;

  if (!ch || IS_NPC(ch) || !ch->desc)
    return;
  if (id_arg && *id_arg)
  {
    id = strtol(id_arg, &end, 10);
    if (*end || id < 1 || id > INT_MAX)
    {
      send_to_char(ch, "Usage: pets revive <fallen pet ID>. Use 'pets fallen' to see IDs and costs.\r\n");
      return;
    }
    if (FIGHTING(ch))
    {
      send_to_char(ch, "You cannot revive a pet during combat.\r\n");
      return;
    }
  }
  if (!MYSQL_PING_CONN(conn))
  {
    send_to_char(ch, "Pet revival is unavailable right now.\r\n");
    return;
  }
  escaped = mysql_escape_string_alloc(conn, GET_NAME(ch));
  if (!escaped)
    return;
  snprintf(query, sizeof(query),
           "SELECT pet_data_id, pet_sdesc, level, vnum FROM pet_data "
           "WHERE owner_name='%s' AND (purchased_pet=1 OR pet_kind IN (6,7,8)) AND pet_dead=1", escaped);
  free(escaped);
  if (id > 0)
    snprintf(query + strlen(query), sizeof(query) - strlen(query), " AND pet_data_id=%ld", id);
  else
    snprintf(query + strlen(query), sizeof(query) - strlen(query), " ORDER BY pet_data_id");
  if (mysql_query(conn, query) || !(result = mysql_store_result(conn)))
  {
    send_to_char(ch, "Pet revival is unavailable right now.\r\n");
    return;
  }
  if (!id)
  {
    send_to_char(ch, "Your fallen pets (revival costs 500 gold per level):\r\n");
    while ((row = mysql_fetch_row(result)))
    {
      level = LIMIT(atoi(row[2]), 1, LVL_IMPL);
      send_to_char(ch, "  ID %s: %s, level %d - %d gold\r\n", row[0], row[1], level, level * 500);
    }
    if (!mysql_num_rows(result))
      send_to_char(ch, "  You have no fallen pets.\r\n");
    send_to_char(ch, "Use 'pets revive <ID>' to restore a pet with its level and XP.\r\n");
    mysql_free_result(result);
    return;
  }
  row = mysql_fetch_row(result);
  if (!row)
  {
    send_to_char(ch, "You have no fallen pet with that ID.\r\n");
    mysql_free_result(result);
    return;
  }
  level = LIMIT(atoi(row[2]), 1, LVL_IMPL);
  cost = level * 500;
  vnum = atoi(row[3]);
  mysql_free_result(result);
  if (!can_add_follower(ch, vnum))
  {
    send_to_char(ch, "You need space for another follower before reviving that pet.\r\n");
    return;
  }
  if (GET_GOLD(ch) < cost)
  {
    send_to_char(ch, "Reviving that pet costs %d gold. You do not have enough gold.\r\n", cost);
    return;
  }

  decrease_gold(ch, cost);
  if (!load_char_pets_filtered(ch, (int)id))
  {
    increase_gold(ch, cost);
    send_to_char(ch, "The pet could not be revived. Your gold has been returned.\r\n");
    return;
  }
  save_char_pets(ch);
  save_char(ch, 0);
  send_to_char(ch, "Your pet has been revived at full health for %d gold, retaining its level and XP.\r\n", cost);
}

static void destroy_pet_holder(struct char_data *pet)
{
  int slot;
  for (slot = 0; slot < NUM_WEARS; slot++)
    if (GET_EQ(pet, slot))
      extract_obj(unequip_char(pet, slot));
  while (pet->carrying)
    extract_obj(pet->carrying);
  extract_char(pet);
}

void discard_fallen_pet(struct char_data *ch, const char *id_arg)
{
  MYSQL_RES *result;
  MYSQL_ROW row;
  char query[1024], *escaped, *end;
  long id, weight = 0;
  int slot, count = 0, vnum, gold;
  struct char_data *holder;
  struct obj_data *obj;

  if (!ch || IS_NPC(ch) || !ch->desc)
    return;
  id = id_arg ? strtol(id_arg, &end, 10) : 0;
  if (!id_arg || !*id_arg || *end || id < 1 || id > INT_MAX || FIGHTING(ch) || IN_ROOM(ch) == NOWHERE)
  {
    send_to_char(ch, "Use 'pets discard <ID> CONFIRM' outside combat to recover gear and permanently discard a fallen pet.\r\n");
    return;
  }
  if (!MYSQL_PING_CONN(conn) || mysql_query(conn, "START TRANSACTION"))
    return;
  escaped = mysql_escape_string_alloc(conn, GET_NAME(ch));
  if (!escaped)
  {
    mysql_query(conn, "ROLLBACK");
    return;
  }
  snprintf(query, sizeof(query), "SELECT vnum, pet_gold FROM pet_data WHERE owner_name='%s' "
           "AND pet_data_id=%ld AND pet_dead=1 AND (purchased_pet=1 OR pet_kind IN (6,7,8)) FOR UPDATE", escaped, id);
  free(escaped);
  if (mysql_query(conn, query) || !(result = mysql_store_result(conn)))
  {
    mysql_query(conn, "ROLLBACK");
    return;
  }
  row = mysql_fetch_row(result);
  if (!row)
  {
    mysql_free_result(result);
    mysql_query(conn, "ROLLBACK");
    send_to_char(ch, "You have no fallen pet with that ID.\r\n");
    return;
  }
  vnum = atoi(row[0]);
  gold = LIMIT(atoi(row[1]), 0, MAX_GOLD);
  mysql_free_result(result);
  holder = read_mobile(vnum, VIRTUAL);
  if (!holder)
  {
    mysql_query(conn, "ROLLBACK");
    send_to_char(ch, "That pet cannot be restored for gear recovery right now.\r\n");
    return;
  }
  char_to_room(holder, IN_ROOM(ch));
  IS_CARRYING_N(holder) = IS_CARRYING_W(holder) = 0;
  if (!pet_load_objs(holder, ch, id))
  {
    mysql_query(conn, "ROLLBACK");
    destroy_pet_holder(holder);
    send_to_char(ch, "The saved gear could not be restored safely. Your fallen pet was retained.\r\n");
    return;
  }
  for (slot = 0; slot < NUM_WEARS; slot++)
    if ((obj = GET_EQ(holder, slot)))
    {
      weight += GET_OBJ_WEIGHT(obj);
      count++;
    }
  for (obj = holder->carrying; obj; obj = obj->next_content)
  {
    weight += GET_OBJ_WEIGHT(obj);
    count++;
  }
  if (GET_GOLD(ch) > MAX_GOLD - gold)
  {
    mysql_query(conn, "ROLLBACK");
    destroy_pet_holder(holder);
    send_to_char(ch, "Bank enough gold to receive the pet's stored gold before discarding it.\r\n");
    return;
  }
  if (IS_CARRYING_W(ch) + weight > CAN_CARRY_W(ch) || IS_CARRYING_N(ch) + count > CAN_CARRY_N(ch))
  {
    mysql_query(conn, "ROLLBACK");
    destroy_pet_holder(holder);
    send_to_char(ch, "Make enough inventory space to carry all of the pet's stored gear first.\r\n");
    return;
  }
  snprintf(query, sizeof(query), "DELETE FROM pet_save_objs WHERE pet_idnum=%ld", id);
  if (mysql_query(conn, query))
  {
    mysql_query(conn, "ROLLBACK");
    destroy_pet_holder(holder);
    return;
  }
  snprintf(query, sizeof(query), "DELETE FROM pet_data WHERE pet_data_id=%ld AND pet_dead=1", id);
  if (mysql_query(conn, query) || mysql_affected_rows(conn) != 1 || mysql_query(conn, "COMMIT"))
  {
    mysql_query(conn, "ROLLBACK");
    destroy_pet_holder(holder);
    return;
  }
  for (slot = 0; slot < NUM_WEARS; slot++)
    if (GET_EQ(holder, slot))
      obj_to_char(unequip_char(holder, slot), ch);
  while ((obj = holder->carrying))
  {
    obj_from_char(obj);
    obj_to_char(obj, ch);
  }
  extract_char(holder);
  if (gold > 0)
    increase_gold(ch, gold);
  save_char(ch, 0);
  Crash_crashsave(ch);
  send_to_char(ch, "You recover the pet's equipment and inventory. The fallen pet has been permanently discarded.\r\n");
}

void save_eidolon_descs(struct char_data *ch)
{
  char query[1000];
  char *end2 = NULL;

  if (!GET_EIDOLON_SHORT_DESCRIPTION(ch) || !GET_EIDOLON_LONG_DESCRIPTION(ch))
    return;

  char *escaped_name_del = mysql_escape_string_alloc(conn, GET_NAME(ch));
  if (!escaped_name_del)
  {
    log("SYSERR: Failed to escape player name in save_eidolon_data delete");
    return;
  }
  snprintf(query, sizeof(query), "DELETE FROM player_eidolons WHERE owner='%s'", escaped_name_del);
  free(escaped_name_del);

  if (mysql_query(conn, query))
  {
    log("SYSERR: 1 Unable to DELETE from player_eidolons: %s", mysql_error(conn));
  }

  snprintf(query, sizeof(query),
           "INSERT INTO player_eidolons (idnum,owner,short_desc,long_desc) VALUES(NULL,");
  end2 =
      stpcpy(query, "INSERT INTO player_eidolons (idnum,owner,short_desc,long_desc) VALUES(NULL,");

  *end2++ = '\'';
  end2 += mysql_real_escape_string(conn, end2, GET_NAME(ch), strlen(GET_NAME(ch)));
  *end2++ = '\'';
  *end2++ = ',';

  if (valid_pet_name(GET_EIDOLON_SHORT_DESCRIPTION(ch)))
  {
    *end2++ = '\'';
    end2 += mysql_real_escape_string(conn, end2, GET_EIDOLON_SHORT_DESCRIPTION(ch),
                                     strlen(GET_EIDOLON_SHORT_DESCRIPTION(ch)));
    *end2++ = '\'';
  }
  else
  {
    *end2++ = '\'';
    *end2++ = '\'';
  }
  *end2++ = ',';
  if (valid_pet_name(GET_EIDOLON_LONG_DESCRIPTION(ch)))
  {
    *end2++ = '\'';
    end2 += mysql_real_escape_string(conn, end2, GET_EIDOLON_LONG_DESCRIPTION(ch),
                                     strlen(GET_EIDOLON_LONG_DESCRIPTION(ch)));
    *end2++ = '\'';
  }
  else
  {
    *end2++ = '\'';
    *end2++ = '\'';
  }
  *end2++ = ')';
  *end2++ = '\0';

  if (mysql_query(conn, query))
  {
    log("SYSERR: 1 Unable to INSERT into player_eidolons: %s", mysql_error(conn));
  }
}

void set_eidolon_descs(struct char_data *ch)
{
  if (!ch)
    return;

  MYSQL_RES *result;
  MYSQL_ROW row;
  char query[200];

  char *escaped_name = mysql_escape_string_alloc(conn, GET_NAME(ch));
  if (!escaped_name)
  {
    log("SYSERR: Failed to escape player name in load_eidolon_data");
    return;
  }
  snprintf(query, sizeof(query), "SELECT * FROM player_eidolons WHERE owner='%s'", escaped_name);
  free(escaped_name);

  if (mysql_query(conn, query))
  {
    log("SYSERR: 1 Unable to SELECT from player_eidolons: %s", mysql_error(conn));
  }

  if (!(result = mysql_store_result(conn)))
  {
    log("SYSERR: 2 Unable to SELECT from player_eidolons: %s", mysql_error(conn));
    return;
  }

  if ((row = mysql_fetch_row(result)))
  {
    GET_EIDOLON_SHORT_DESCRIPTION(ch) = strdup(row[2]);
    GET_EIDOLON_LONG_DESCRIPTION(ch) = strdup(row[3]);
  }

  mysql_free_result(result);
}

/* New potion storage load function - loads individual potions */
static void load_potions_new(FILE *fl, struct char_data *ch)
{
  int count = 0, i = 0, num = 0, num2 = 0;
  int version = 0;
  char line[MAX_INPUT_LENGTH + 1];
  struct stored_potion *pot;
  
  ch->player_specials->saved.stored_potion_count = 0;
  
  /* Read version marker or first spell_id */
  get_line(fl, line);
  sscanf(line, "%d", &version);
  
  /* Detect if this is old format (spell_id, quantity pairs) or new format (version marker) */
  /* New format: first number is version (currently 2)
     Old format: first number is spell_id or -1 terminator */
  if (version == 2)
  {
    /* This is NEW format with version marker - read the actual count */
    get_line(fl, line);
    sscanf(line, "%d", &count);
    
    /* Cap at maximum to prevent buffer overflow */
    if (count > MAX_STORED_POTIONS)
      count = MAX_STORED_POTIONS;
    
    for (i = 0; i < count; i++)
    {
      pot = &ch->player_specials->saved.stored_potions[i];
      
      /* Read potion name */
      get_line(fl, line);
      pot->name = strdup(line);
      
      /* Read potion attributes */
      get_line(fl, line);
      pot->vnum = 0;  /* Initialize vnum */
      sscanf(line, "%d %d %d %d %d %d %d", 
             &pot->cast_level, 
             &pot->spells[0], 
             &pot->spells[1], 
             &pot->spells[2],
             &pot->num_spells,
             &pot->quantity,
             &pot->vnum);
      
      ch->player_specials->saved.stored_potion_count++;
    }
    
    /* Read and discard the -1 terminator */
    get_line(fl, line);
    
    /* Consolidate duplicate potions */
    consolidate_stored_potions(ch);
  }
  else
  {
    /* This is OLD format - load old spell-based potions */
    num = version;
    if (num != 0)
      STORED_POTIONS(ch, num) = num2;
    
    do
    {
      get_line(fl, line);
      sscanf(line, "%d %d", &num, &num2);
      if (num != 0)
        STORED_POTIONS(ch, num) = num2;
    } while (num != -1);
    
    /* Migrate old system to new system */
    migrate_potions_to_new_system(ch);
  }
}

/* Consolidate duplicate stored potions by merging entries with same name, level, and spells */
static void consolidate_stored_potions(struct char_data *ch)
{
  int i, j, k;
  int consolidated_count = 0;
  struct stored_potion consolidated[MAX_STORED_POTIONS];
  
  /* Clear consolidated array */
  memset(consolidated, 0, sizeof(consolidated));
  
  /* Process each stored potion */
  for (i = 0; i < ch->player_specials->saved.stored_potion_count; i++)
  {
    struct stored_potion *current = &ch->player_specials->saved.stored_potions[i];
    
    /* Strip color from current potion name for consistent comparison */
    if (current->name)
      strip_colors(current->name);
    
    bool found_match = false;
    
    /* Check if we've already consolidated a matching potion */
    for (j = 0; j < consolidated_count; j++)
    {
      struct stored_potion *check = &consolidated[j];
      
      /* Check if name, level, and spells match */
      if (check->cast_level == current->cast_level && 
          check->num_spells == current->num_spells && 
          strcmp(check->name, current->name) == 0)
      {
        /* Verify all spells match */
        bool spells_match = true;
        for (k = 0; k < current->num_spells; k++)
        {
          if (check->spells[k] != current->spells[k])
          {
            spells_match = false;
            break;
          }
        }
        
        if (spells_match)
        {
          /* Merge quantities */
          check->quantity += current->quantity;
          found_match = true;
          
          /* Free the original name since we're consolidating */
          if (current->name)
            free(current->name);
          break;
        }
      }
    }
    
    /* If no match found, add to consolidated array */
    if (!found_match && consolidated_count < MAX_STORED_POTIONS)
    {
      consolidated[consolidated_count] = *current;
      consolidated_count++;
    }
  }
  
  /* Copy consolidated array back to character */
  for (i = 0; i < consolidated_count; i++)
  {
    ch->player_specials->saved.stored_potions[i] = consolidated[i];
  }
  ch->player_specials->saved.stored_potion_count = consolidated_count;
}

/* Migration function - convert old spell-based potions to new individual potion system */
static void migrate_potions_to_new_system(struct char_data *ch)
{
  int i, j;
  int potion_count = 0;
  struct stored_potion *pot;
  
  /* Skip migration if already migrated */
  if (ch->player_specials->saved.stored_potion_count > 0)
    return;
  
  /* Check old potion array for any stored potions */
  for (i = 0; i < MAX_SPELLS; i++)
  {
    if (STORED_POTIONS(ch, i) > 0 && potion_count < MAX_STORED_POTIONS)
    {
      pot = &ch->player_specials->saved.stored_potions[potion_count];
      
      /* Create default name based on spell */
      char temp_name[256] = {0};
      snprintf(temp_name, sizeof(temp_name), "a potion of %s", spell_info[i].name);
      pot->name = strdup(temp_name);
      
      /* Set cast level (default to circle of the spell) */
      int spell_circle = 1;
      for (j = 0; j < NUM_CLASSES; j++)
      {
        if (!IS_SPELLCASTER_CLASS(j))
          continue;
        int circle = compute_spells_circle(ch, j, i, 0, 0);
        if (circle > 0 && circle <= 9)
        {
          spell_circle = circle;
          break;
        }
      }
      pot->cast_level = spell_circle;
      
      /* Store the single spell */
      pot->spells[0] = i;
      pot->spells[1] = -1;
      pot->spells[2] = -1;
      pot->num_spells = 1;
      
      /* Store the quantity */
      pot->quantity = STORED_POTIONS(ch, i);
      
      /* Initialize vnum to prototype */
      pot->vnum = ITEM_PROTOTYPE;
      
      potion_count++;
      STORED_POTIONS(ch, i) = 0; /* Clear old system */
    }
  }
  
  ch->player_specials->saved.stored_potion_count = potion_count;
}
