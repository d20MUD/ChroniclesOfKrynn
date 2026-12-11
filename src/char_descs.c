/* Copywright 2007 Stephen Squires */

#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "spells.h"
#include "interpreter.h"
#include "constants.h"
#include "act.h"
#include "handler.h"
#include "comm.h"
#include "char_descs.h"
#include "race.h"
#include "roleplay.h"
#include "dg_scripts.h"
#include "class.h"
#include "dg_event.h"
#include "actions.h"
#include "mail.h"
#include "epic_destiny_player.h"

/* External function declarations */
void update_player_last_on(void);

const char *const eye_descriptions[] = {"undefined",
                                        "blue",
                                        "green",
                                        "brown",
                                        "hazel",
                                        "aquamarine",
                                        "emerald",
                                        "sapphire",
                                        "chocolate",
                                        "honey-tinged",
                                        "wild-looking",
                                        "crazed",
                                        "gleaming",
                                        "glowing",
                                        "intelligent",
                                        "wise-looking",
                                        "shimmering",
                                        "stern",
                                        "calm-looking",
                                        "serene",
                                        "serious-looking",
                                        "sad",
                                        "cheerful",
                                        "intense",
                                        "fierce",
                                        "wild",
                                        "kind-looking",
                                        "lavender",
                                        "tired-looking",
                                        "bored-looking",
                                        "bright",
                                        "alert",
                                        "angry-looking",
                                        "mischevious",
                                        "glaring",
                                        "appraising",
                                        "mysterious",
                                        "emotionless",
                                        "blank",
                                        "disapproving",
                                        "caring",
                                        "compassionate",
                                        "fearful",
                                        "fearless",
                                        "searching",
                                        "blind",
                                        "\n"};

const char *const nose_descriptions[] = {"undefined",
                                         "a big",
                                         "a large",
                                         "a small",
                                         "a button",
                                         "a crooked",
                                         "a hooked",
                                         "a hawk-like",
                                         "a bulbous",
                                         "a thin",
                                         "a long",
                                         "a misshapen",
                                         "a broken",
                                         "a noble-looking",
                                         "a short and thin",
                                         "a short and wide",
                                         "a long and wide",
                                         "a long and thin",
                                         "a perfect-looking",
                                         "a rosy-red",
                                         "a runny",
                                         "a hairy",
                                         "a fair",
                                         "a pretty",
                                         "a handsome",
                                         "\n"};

const char *const ear_descriptions[] = {

    "undefined",
    "large",
    "big",
    "long",
    "small",
    "prominent",
    "misshapen",
    "pointed",
    "scarred",
    "tattooed",
    "pierced",
    "tattooed",
    "multiply pierced",
    "astute",
    "alert",
    "torn and tattered",
    "\n"};

const char *const face_descriptions[] = {

    "undefined", "handsome",  "pretty",   "ugly",       "attractive", "comely",      "unattractive",
    "scarred",   "monstrous", "fierce",   "mouse-like", "hawk-like",  "rat-like",    "horse-like",
    "bullish",   "fine",      "noble",    "chubby",     "fair",       "bull-like",   "pig-like",
    "masculine", "feminine",  "boyish",   "girlish",    "garish",     "frightening", "demon-like",
    "angellic",  "celestial", "infernal", "robotic",    "\n"};

const char *const scar_descriptions[] = {

    "undefined",
    "a scar on the right cheek",
    "a scar on the left cheek",
    "a scar across the left eye",
    "a scar across the right eye",
    "a scar across the chin",
    "a scar across the nose",
    "a scar across the neck",
    "scars all over the face",
    "a scar on the left hand",
    "a scar on the right hand",
    "a scar on the left arm",
    "a scar on the right arm",
    "a scar across the chest",
    "a scar across the torso",
    "scars all over the body",
    "a scar on the back",
    "scars all over the back",
    "a scar on the left leg",
    "a scar on the right leg",
    "a scar on the left foot",
    "a scar on the right foot",
    "scars all over the legs",
    "\n"};

const char *const hair_descriptions[] = {

    "undefined",
    "short red hair",
    "long red hair",
    "cropped red hair",
    "a red pony-tail",
    "a red topknot",
    "a red crown of hair",
    "short auburn hair",
    "long auburn hair",
    "cropped auburn hair",
    "an auburn pony-tail",
    "an auburn topknot",
    "an auburn crown of hair",
    "short blonde hair",
    "long blonde hair",
    "cropped blonde hair",
    "a blonde pony-tail",
    "a blonde topknot",
    "a blonde crown of hair",
    "short sandy-blonde hair",
    "long sandy-blonde hair",
    "cropped sandy-blonde hair",
    "a sandy-blonde pony-tail",
    "a sandy-blonde topknot",
    "a sandy-blonde crown of hair",
    "short brown hair",
    "long brown hair",
    "cropped brown hair",
    "a brown pony-tail",
    "a brown topknot",
    "a brown crown of hair",
    "short black hair",
    "long black hair",
    "cropped black hair",
    "a black pony-tail",
    "a black topknot",
    "a black crown of hair",
    "short white hair",
    "long white hair",
    "cropped white hair",
    "a white pony-tail",
    "a white topknot",
    "a white crown of hair",
    "short silver hair",
    "long silver hair",
    "cropped silver hair",
    "a silver pony-tail",
    "a silver topknot",
    "a white crown of silver",
    "long dreadlocks",
    "long, braided hair",
    "braided corn-rows",
    "a shaven, tattooed scalp",
    "a bald, misshapen head",
    "a single, long braid",
    "a shaven head and braided topknot",
    "a bald head",
    "a cleanly-shaven head",
    "\n"};

const char *const build_descriptions[] = {

    "undefined",  "tall",     "short",          "stocky",   "average",  "huge",
    "monstrous",  "gigantic", "tiny",           "delicate", "frail",    "towering",
    "snake-like", "wiry",     "bulging",        "obese",    "chubby",   "muscular",
    "thin",       "athletic", "barrel-chested", "sinewy",   "sculpted", "solid",
    "normal",     "lithe",    "curvy",          "hulking",  "\n"};

const char *const complexion_descriptions[] = {

    "undefined", "white", "pale",      "dark",  "tanned", "bronzed",   "freckled", "weathered",
    "brown",     "black", "chocolate", "olive", "fair",   "jet black", "\n"};

const char *const fur_descriptions[] = {"undefined",
                                        "white fur",
                                        "brown fur",
                                        "black fur",
                                        "reddish fur",
                                        "grey fur",
                                        "white and brown fur",
                                        "white and black fur",
                                        "white and red fur",
                                        "white and grey fur",
                                        "brown and black fur",
                                        "brown and red fur",
                                        "brown and grey fur",
                                        "black and red fur",
                                        "black and grey fur",
                                        "red and grey fur",
                                        "\n"};

const char *const skin_descriptions[] = {
    "undefined",   "white skin",  "brown skin", "dark brown skin", "light brown skin",
    "black skin",  "green skin",  "blue skin",  "red skin",        "orange skin",
    "purple skin", "yellow skin", "\n"};

const char *const scales_descriptions[] = {
    "undefined",         "white scales",       "brown scales",
    "dark brown scales", "light brown scales", "black scales",
    "green scales",      "blue scales",        "red scales",
    "orange scales",     "purple scales",      "yellow scales",
    "gold scales",       "silver scales",      "brass scales",
    "bronze scales",     "copper scales",      "\n"};

const char *horn_descriptions[] = {"a pair of short horns",  "a pair of long horns",
                                   "a pair of curved horns", "multiple short horns",
                                   "a crown of short horns", "a ridge of short horns",
                                   "ridges of short horns",  "\n"};

static char *format_short_desc(int race, int age, int sex, int pcd1, int pca1, int pcd2, int pca2, const char *destiny)
{
  int i = 0;
  char desc[MEDIUM_STRING];
  char adj1[SMALL_STRING];
  char adj2[SMALL_STRING];
  char final[MEDIUM_STRING * 2]; /* Increased to handle desc + adj1 + adj2 */

  /* Invalid saved selections cannot index outside the shared adjective tables. */
  if (!valid_short_desc_feature(pcd1, pca1))
    pcd1 = pca1 = 0;
  if (!valid_short_desc_feature(pcd2, pca2))
    pcd2 = pca2 = 0;

  if (destiny)
    snprintf(desc, sizeof(desc), "%s %s %s", AN(race_list[race].name),
             race_list[race].name, destiny);
  else
    snprintf(desc, sizeof(desc), "%s %s %s %s", AN(character_ages[age]),
             character_ages[age], genders[(int)sex], race_list[(int)race].name);
  snprintf(adj1, sizeof(adj1), "\tn");
  snprintf(adj2, sizeof(adj2), "\tn");

  switch (pcd1)
  {
  case FEATURE_TYPE_FUR:
    snprintf(adj1, sizeof(adj1), " with %s", fur_descriptions[pca1]);
    break;

  case FEATURE_TYPE_SKIN:
    snprintf(adj1, sizeof(adj1), " with %s", skin_descriptions[pca1]);
    break;

  case FEATURE_TYPE_SCALES:
    snprintf(adj1, sizeof(adj1), " with %s", scales_descriptions[pca1]);
    break;

  case FEATURE_TYPE_HORNS:
    snprintf(adj1, sizeof(adj1), " with %s", horn_descriptions[pca1]);
    break;

  case FEATURE_TYPE_EYES:
    snprintf(adj1, sizeof(adj1), " with %s eyes", eye_descriptions[pca1]);
    break;

  case FEATURE_TYPE_NOSE:
    snprintf(adj1, sizeof(adj1), " with %s nose", nose_descriptions[pca1]);
    break;

  case FEATURE_TYPE_EARS:
    snprintf(adj1, sizeof(adj1), " with %s ears", ear_descriptions[pca1]);
    break;

  case FEATURE_TYPE_FACE:
    snprintf(adj1, sizeof(adj1), " with %s features", face_descriptions[pca1]);
    break;

  case FEATURE_TYPE_SCAR:
    snprintf(adj1, sizeof(adj1), " with %s", scar_descriptions[pca1]);
    break;

  case FEATURE_TYPE_HAIR:
    snprintf(adj1, sizeof(adj1), " with %s", hair_descriptions[pca1]);
    break;

  case FEATURE_TYPE_BUILD:
    snprintf(adj1, sizeof(adj1), " with %s %s frame", AN(build_descriptions[pca1]),
             build_descriptions[pca1]);
    break;

  case FEATURE_TYPE_COMPLEXION:
    snprintf(adj1, sizeof(adj1), " with %s %s %s", AN(complexion_descriptions[pca1]),
             complexion_descriptions[pca1], "complexion");
    break;
  }

  switch (pcd2)
  {
  case FEATURE_TYPE_FUR:
    snprintf(adj2, sizeof(adj2), " with %s", fur_descriptions[pca2]);
    break;

  case FEATURE_TYPE_SKIN:
    snprintf(adj2, sizeof(adj2), " with %s", skin_descriptions[pca2]);
    break;

  case FEATURE_TYPE_HORNS:
    snprintf(adj2, sizeof(adj2), " with %s", horn_descriptions[pca2]);
    break;

  case FEATURE_TYPE_SCALES:
    snprintf(adj2, sizeof(adj2), " with %s", scales_descriptions[pca2]);
    break;

  case FEATURE_TYPE_EYES:
    snprintf(adj2, sizeof(adj2), " and %s eyes", eye_descriptions[pca2]);
    break;

  case FEATURE_TYPE_NOSE:
    snprintf(adj2, sizeof(adj2), " and %s nose", nose_descriptions[pca2]);
    break;

  case FEATURE_TYPE_EARS:
    snprintf(adj2, sizeof(adj2), " and %s ears", ear_descriptions[pca2]);
    break;

  case FEATURE_TYPE_FACE:
    snprintf(adj2, sizeof(adj2), " and %s features", face_descriptions[pca2]);
    break;

  case FEATURE_TYPE_SCAR:
    snprintf(adj2, sizeof(adj2), " and %s", scar_descriptions[pca2]);
    break;

  case FEATURE_TYPE_HAIR:
    snprintf(adj2, sizeof(adj2), " and %s", hair_descriptions[pca2]);
    break;

  case FEATURE_TYPE_BUILD:
    snprintf(adj2, sizeof(adj2), " and %s %s frame", AN(build_descriptions[pca2]),
             build_descriptions[pca2]);
    break;

  case FEATURE_TYPE_COMPLEXION:
    snprintf(adj2, sizeof(adj2), " and %s %s complexion", AN(complexion_descriptions[pca2]),
             complexion_descriptions[pca2]);
    break;
  }

  snprintf(final, sizeof(final), "%s%s%s", desc, adj1, adj2);

  for (i = 0; i < strlen(final); i++)
    final[i] = tolower((unsigned char) final[i]);

  return strdup(final);
}

/* Innate Sivak forms are snapshots, never pointers into a slain character. */
struct sivak_form *active_sivak_form(struct char_data *ch)
{
  struct sivak_form *form;
  if (!ch || IS_NPC(ch) || !ch->player_specials || GET_REAL_RACE(ch) != DL_RACE_SIVAK_DRACONIAN ||
      !ch->player_specials->saved.sivak_active_form)
    return NULL;
  for (form = ch->player_specials->saved.sivak_forms; form; form = form->next)
    if (form->id == ch->player_specials->saved.sivak_active_form)
      return form;
  return NULL;
}

void free_sivak_forms(struct char_data *ch)
{
  struct sivak_form *form, *next;
  if (!ch || IS_NPC(ch) || !ch->player_specials)
    return;
  for (form = ch->player_specials->saved.sivak_forms; form; form = next)
  {
    next = form->next;
    free(form);
  }
  ch->player_specials->saved.sivak_forms = NULL;
  ch->player_specials->saved.sivak_active_form = 0;
}

/* Tildes delimit strings in player files. Snapshot text cannot introduce records. */
static void copy_sivak_text(char *dest, size_t size, const char *source)
{
  char *p;
  snprintf(dest, size, "%s", source ? source : "");
  for (p = dest; *p; p++)
    if (*p == '~')
      *p = '-';
}

void remember_sivak_kill(struct char_data *killer, struct char_data *victim)
{
  struct sivak_form *form, snapshot;
  int race;
  long source;
  char *description;
  if (!killer || !victim || killer == victim || IS_NPC(killer) ||
      GET_REAL_RACE(killer) != DL_RACE_SIVAK_DRACONIAN ||
      IN_ROOM(victim) == NOWHERE || IN_ARENA(victim) ||
      (IN_ROOM(killer) != NOWHERE && IN_ARENA(killer)))
    return;
  race = GET_RACE(victim);
  if (IS_NPC(victim))
  {
    if (race != RACE_TYPE_HUMANOID || MOB_FLAGGED(victim, MOB_NOKILL))
      return;
    /* NPC races are creature families, not PC race indices. Do not invent one. */
    race = DL_RACE_SIVAK_DRACONIAN;
    source = GET_MOB_VNUM(victim);
  }
  else
  {
    if (race < 0 || race >= NUM_EXTENDED_RACES || race_list[race].family != RACE_TYPE_HUMANOID ||
        (IS_MORPHED(victim) && IS_MORPHED(victim) != RACE_TYPE_HUMANOID))
      return;
    source = GET_IDNUM(victim);
  }
  memset(&snapshot, 0, sizeof(snapshot));
  snapshot.source = source;
  snapshot.npc = !!IS_NPC(victim);
  snapshot.race = race;
  snapshot.size = GET_SIZE(victim);
  snapshot.sex = IS_IRDA_FORM(victim) ? IRDA_APPEARANCE(victim).sex :
                 IS_SIVAK_FORM(victim) ? active_sivak_form(victim)->sex : GET_SEX(victim);
  description = IS_NPC(victim) ? strdup(GET_SHORT(victim) ? GET_SHORT(victim) : "a humanoid") :
                                current_short_desc(victim);
  copy_sivak_text(snapshot.short_desc, sizeof(snapshot.short_desc), description);
  copy_sivak_text(snapshot.description, sizeof(snapshot.description),
                  has_altered_form(victim) || !victim->player.description ? description : victim->player.description);
  free(description);
  /* Repeated identical kills do not grow the collection; distinct appearances remain reusable. */
  for (form = killer->player_specials->saved.sivak_forms; form; form = form->next)
    if (form->npc == snapshot.npc && form->source == source && form->race == race &&
        form->size == snapshot.size && form->sex == snapshot.sex &&
        !strcmp(form->short_desc, snapshot.short_desc) && !strcmp(form->description, snapshot.description))
      return;
  CREATE(form, struct sivak_form, 1);
  snapshot.id = ++killer->player_specials->saved.disguise_generation;
  snapshot.next = killer->player_specials->saved.sivak_forms;
  *form = snapshot;
  killer->player_specials->saved.sivak_forms = form;
  save_char(killer, 0);
  send_to_char(killer, "You learn a Sivak form: %s. Use 'disguise forms' to view your forms.\r\n", form->short_desc);
}

void sivak_form_command(struct char_data *ch, const char *argument)
{
  struct sivak_form *form;
  unsigned long long id;
  char *end;
  if (!ch || IS_NPC(ch) || GET_REAL_RACE(ch) != DL_RACE_SIVAK_DRACONIAN)
  {
    if (ch)
      send_to_char(ch, "Only Sivak draconians can assume forms learned from their kills.\r\n");
    return;
  }
  if (!*argument)
  {
    send_to_char(ch, "Learned humanoid forms:\r\n");
    for (form = ch->player_specials->saved.sivak_forms; form; form = form->next)
      send_to_char(ch, "%llu) %s%s\r\n", form->id, form->short_desc,
                   active_sivak_form(ch) == form ? " (active)" : "");
    send_to_char(ch, "Usage: disguise form <number|remove>\r\n");
    return;
  }
  if (ch->destiny_hybrid || IS_ALTER_SELF(ch) || IS_IRDA_FORM(ch) || IS_WILDSHAPED(ch) || IS_MORPHED(ch) ||
      GET_DISGUISE_RACE(ch) || affected_by_spell(ch, SPELL_POLYMORPH))
  {
    send_to_char(ch, "End your other transformation before assuming a Sivak form.\r\n");
    return;
  }
  if (!str_cmp(argument, "remove"))
  {
    ch->player_specials->saved.sivak_active_form = 0;
    send_to_char(ch, "You return to your natural Sivak form.\r\n");
  }
  else
  {
    if (!isdigit((unsigned char)*argument))
    {
      send_to_char(ch, "Choose a number from 'disguise forms'.\r\n");
      return;
    }
    errno = 0;
    id = strtoull(argument, &end, 10);
    while (isspace((unsigned char)*end)) end++;
    if (errno || *end || !id)
      return;
    for (form = ch->player_specials->saved.sivak_forms; form; form = form->next)
      if (form->id == id)
        break;
    if (!form)
    {
      send_to_char(ch, "You have not learned that form from a humanoid you killed.\r\n");
      return;
    }
    ch->player_specials->saved.sivak_active_form = form->id;
    send_to_char(ch, "You assume the form of %s.\r\n", form->short_desc);
  }
  save_char(ch, 0);
  act("$n changes form.", TRUE, ch, 0, 0, TO_ROOM);
  USE_STANDARD_ACTION(ch);
}

/* Preserve snapshot bytes across sessions, including long lines and color codes.
 * Oversized/invalid fields are consumed so the following pfile tag stays aligned. */
static bool read_sivak_text(FILE *fl, char *dest, size_t size)
{
  size_t used = 0;
  int c;
  bool overflow = FALSE;
  while ((c = fgetc(fl)) != EOF && c != '~')
  {
    if (used + 1 < size)
      dest[used++] = c;
    else
      overflow = TRUE;
  }
  dest[used] = '\0';
  if (c == EOF)
    return FALSE;
  c = fgetc(fl);
  if (c == '\r') c = fgetc(fl);
  if (c != '\n' && c != EOF) ungetc(c, fl);
  return !overflow;
}

void load_sivak_form(struct char_data *ch, const char *line, FILE *fl)
{
  struct sivak_form form, *entry;
  int npc, fields;
  bool valid_short, valid_description;
  memset(&form, 0, sizeof(form));
  fields = sscanf(line, "%llu %ld %d %d %d %d", &form.id, &form.source, &npc,
                  &form.race, &form.size, &form.sex);
  valid_short = read_sivak_text(fl, form.short_desc, sizeof(form.short_desc));
  valid_description = read_sivak_text(fl, form.description, sizeof(form.description));
  if (fields == 6 && form.id && npc >= 0 && npc <= 1 && form.race >= 0 &&
      form.race < NUM_EXTENDED_RACES && race_list[form.race].name &&
      race_list[form.race].family == RACE_TYPE_HUMANOID &&
      form.size >= SIZE_FINE && form.size <= SIZE_COLOSSAL &&
      form.sex >= SEX_NEUTRAL && form.sex <= SEX_FEMALE && valid_short && valid_description && *form.short_desc)
  {
    form.npc = npc;
    for (entry = ch->player_specials->saved.sivak_forms; entry; entry = entry->next)
      if (entry->id == form.id)
        break;
    if (!entry)
    {
      CREATE(entry, struct sivak_form, 1);
      entry->next = ch->player_specials->saved.sivak_forms;
      ch->player_specials->saved.sivak_forms = entry;
    }
    form.next = entry->next;
    *entry = form;
    if (form.id > ch->player_specials->saved.disguise_generation)
      ch->player_specials->saved.disguise_generation = form.id;
  }
}

static const char *short_desc_destiny(struct char_data *ch)
{
  if (!ch || IS_NPC(ch) || !ch->player_specials ||
      EPIC_DESTINY(ch).schema != EPIC_DESTINY_SCHEMA)
    return NULL;
  if (EPIC_DESTINY(ch).destiny == DESTINY_LICH) return "lich";
  if (EPIC_DESTINY(ch).destiny == DESTINY_DEATH_KNIGHT) return "death knight";
  return NULL;
}

char *current_short_desc(struct char_data *ch)
{
  if (IS_SIVAK_FORM(ch))
    return strdup(active_sivak_form(ch)->short_desc);
  if (IS_IRDA_FORM(ch))
  {
    struct disguise_appearance *form = &IRDA_APPEARANCE(ch);
    return format_short_desc(GET_RACE(ch), form->age, form->sex,
                             form->descriptor1, form->adjective1, form->descriptor2, form->adjective2, NULL);
  }
  return format_short_desc(GET_RACE(ch), GET_CH_AGE(ch), GET_SEX(ch),
                           GET_PC_DESCRIPTOR_1(ch), GET_PC_ADJECTIVE_1(ch),
                           GET_PC_DESCRIPTOR_2(ch), GET_PC_ADJECTIVE_2(ch),
                           has_altered_form(ch) ? NULL : short_desc_destiny(ch));
}

/* Natural traits are rendered directly; never temporarily mutate the subject. */
char *current_true_desc(struct char_data *ch)
{
  if (IS_NPC(ch))
    return strdup(GET_NAME(ch));
  return format_short_desc(GET_REAL_RACE(ch), GET_CH_AGE(ch), GET_SEX(ch),
                           GET_PC_DESCRIPTOR_1(ch), GET_PC_ADJECTIVE_1(ch),
                           GET_PC_DESCRIPTOR_2(ch), GET_PC_ADJECTIVE_2(ch), short_desc_destiny(ch));
}

bool has_altered_form(struct char_data *ch)
{
  return ch && !IS_NPC(ch) && (IS_ALTER_SELF(ch) || IS_IRDA_FORM(ch) || IS_SIVAK_FORM(ch) || GET_DISGUISE_RACE(ch) ||
          IS_MORPHED(ch) || AFF_FLAGGED(ch, AFF_WILD_SHAPE));
}

int perceived_race(struct char_data *subject, struct char_data *observer)
{
  if (!IS_NPC(subject) && has_true_sight(observer))
    return GET_REAL_RACE(subject);
  if (HAS_DISGUISE(subject) && !IS_ALTER_SELF(subject) && !IS_IRDA_FORM(subject) && !IS_SIVAK_FORM(subject) && !disguise_detected(observer, subject))
    return COSMETIC_DISGUISE(subject).race;
  return GET_RACE(subject);
}

/* Describe the physical transformation, independently of the observer's sight.
 * Legacy shapechange stores a creature family; older animal shapes store a subtype. */
char *current_altered_desc(struct char_data *ch)
{
  const char *name = NULL;
  char description[MAX_INPUT_LENGTH];
  int race = GET_DISGUISE_RACE(ch), family = IS_MORPHED(ch), i;
  if (IS_ALTER_SELF(ch) || IS_IRDA_FORM(ch) || IS_SIVAK_FORM(ch))
    return current_short_desc(ch);
  if (race > 0 && race < NUM_EXTENDED_RACES && race_list[race].name)
    name = race_list[race].name;
  else if (family == RACE_TYPE_ANIMAL && SUBRACE(ch) > 0 && SUBRACE(ch) < MAX_PC_SUBRACES)
    name = shape_types[SUBRACE(ch)];
  else if (family > 0 && family < NUM_RACE_TYPES)
    name = race_family_types[family];
  if (!name)
    name = "altered creature";
  snprintf(description, sizeof(description), "%s %s", AN(name), name);
  for (i = 0; description[i]; i++)
    description[i] = tolower((unsigned char)description[i]);
  return strdup(description);
}

bool valid_short_desc_feature(int feature, int adjective)
{
  if (feature == FEATURE_TYPE_UNDEFINED)
    return adjective == 0;
  return feature >= FEATURE_TYPE_EYES && feature <= NUM_FEATURE_TYPES &&
         adjective > 0 && adjective < count_adjective_types(feature);
}

bool parse_short_desc_feature(const char *choice, int *feature, int *adjective)
{
  static const char *names[] = {"none", "eyes", "nose", "ears", "face", "scar", "hair",
                                "build", "complexion", "fur", "skin", "horns", "scales"};
  char name[32], *end;
  const char *colon = strchr(choice, ':');
  long number;
  int type;
  if (!str_cmp(choice, "none"))
  {
    *feature = *adjective = 0;
    return TRUE;
  }
  if (!colon || colon == choice || colon - choice >= sizeof(name))
    return FALSE;
  memcpy(name, choice, colon - choice);
  name[colon - choice] = '\0';
  for (type = 1; type <= NUM_FEATURE_TYPES; type++)
    if (!str_cmp(name, names[type]))
      break;
  if (type > NUM_FEATURE_TYPES)
  {
    number = strtol(name, &end, 10);
    if (!*name || *end || number < 1 || number > NUM_FEATURE_TYPES)
      return FALSE;
    type = number;
  }
  number = strtol(colon + 1, &end, 10);
  if (end == colon + 1 || *end || number <= 0 || number >= count_adjective_types(type))
    return FALSE;
  *feature = type;
  *adjective = number;
  return TRUE;
}

/* Description functions consistently return allocated strings. */
char *current_morphed_desc(struct char_data *ch)
{
  char desc[MEDIUM_STRING * 2 + 32];
  char *base = current_altered_desc(ch);
  snprintf(desc, sizeof(desc), "%s (morphed)", base);
  free(base);
  return strdup(desc);
}

char *current_wildshape_desc(struct char_data *ch)
{
  char desc[MEDIUM_STRING * 2 + 32];
  char *base = current_altered_desc(ch);
  snprintf(desc, sizeof(desc), "%s (wildshaped)", base);
  free(base);
  return strdup(desc);
}

char *current_disguise_desc(struct char_data *ch)
{
  struct disguise_appearance *appearance = &COSMETIC_DISGUISE(ch);
  if (!HAS_DISGUISE(ch))
    return current_short_desc(ch);
  return format_short_desc((IS_ALTER_SELF(ch) || IS_IRDA_FORM(ch) || IS_SIVAK_FORM(ch)) ? GET_RACE(ch) : appearance->race, appearance->age, appearance->sex,
                           appearance->descriptor1, appearance->adjective1,
                           appearance->descriptor2, appearance->adjective2, NULL);
}

/* Parse selections from the same feature/adjective tables as natural descriptions. */
bool parse_form_appearance(struct char_data *ch, const char *argument,
                           struct disguise_appearance *appearance, bool innate)
{
  char input[MAX_INPUT_LENGTH], *fields[5], *cursor, *separator;
  int count = 0, i, race = -1, age = -1, sex = -1;
  if (!argument || !*argument || strlen(argument) >= sizeof(input))
    goto invalid;
  snprintf(input, sizeof(input), "%s", argument);
  cursor = input;
  do
  {
    if (count == 5)
      goto invalid;
    separator = strchr(cursor, '|');
    if (separator)
      *separator = '\0';
    skip_spaces(&cursor);
    fields[count++] = cursor;
    i = strlen(cursor);
    while (i > 0 && isspace((unsigned char)cursor[i - 1]))
      cursor[--i] = '\0';
    cursor = separator ? separator + 1 : NULL;
  } while (cursor);
  if (count == 2)
    goto invalid;
  for (i = 0; i < NUM_EXTENDED_RACES; i++)
    if (race_list[i].name && *race_list[i].name && !str_cmp(fields[0], race_list[i].name))
    {
      race = i;
      break;
    }
  if (race < 0)
    goto invalid;
  if (race_list[race].family != RACE_TYPE_HUMANOID || (!innate && race_list[race].size != GET_SIZE(ch)))
    goto invalid;
  if (count == 1)
  {
    age = GET_CH_AGE(ch);
    sex = GET_SEX(ch);
  }
  else
  {
    for (i = 0; i < NUM_CHARACTER_AGES; i++)
      if (!str_cmp(fields[1], character_ages[i]))
        age = i;
    for (i = SEX_NEUTRAL; i <= SEX_FEMALE; i++)
      if (!str_cmp(fields[2], genders[i]))
        sex = i;
  }
  if (age < 0 || age >= NUM_CHARACTER_AGES || sex < 0 || sex > SEX_FEMALE)
    goto invalid;
  memset(appearance, 0, sizeof(*appearance));
  if (count >= 4)
  {
    if (!parse_short_desc_feature(fields[3], &appearance->descriptor1, &appearance->adjective1) ||
        (count >= 5 && !parse_short_desc_feature(fields[4], &appearance->descriptor2, &appearance->adjective2)))
      goto invalid;
  }
  else
  {
    appearance->descriptor1 = GET_PC_DESCRIPTOR_1(ch);
    appearance->adjective1 = GET_PC_ADJECTIVE_1(ch);
    appearance->descriptor2 = GET_PC_DESCRIPTOR_2(ch);
    appearance->adjective2 = GET_PC_ADJECTIVE_2(ch);
    if (!valid_short_desc_feature(appearance->descriptor1, appearance->adjective1) ||
        !valid_short_desc_feature(appearance->descriptor2, appearance->adjective2))
      goto invalid;
  }
  appearance->race = race;
  appearance->age = age;
  appearance->sex = sex;
  return TRUE;
invalid:
  send_to_char(ch, "Choose a valid race | age | gender | feature:adjective | feature:adjective.\r\n"
                   "Use disguise descriptors <feature> for adjective choices, or none.\r\n");
  return FALSE;
}

bool parse_disguise_appearance(struct char_data *ch, const char *argument,
                               struct disguise_appearance *appearance)
{
  return parse_form_appearance(ch, argument, appearance, FALSE);
}

void load_irda_form(struct char_data *ch, const char *line)
{
  struct disguise_appearance form;
  memset(&form, 0, sizeof(form));
  if (sscanf(line, "%llu %d %d %d %d %d %d %d", &form.instance, &form.race, &form.age,
             &form.sex, &form.descriptor1, &form.adjective1, &form.descriptor2, &form.adjective2) != 8 ||
      !form.instance || form.race < 0 || form.race >= NUM_EXTENDED_RACES ||
      !race_list[form.race].name || race_list[form.race].family != RACE_TYPE_HUMANOID ||
      form.age < 0 || form.age >= NUM_CHARACTER_AGES || form.sex < SEX_NEUTRAL || form.sex > SEX_FEMALE ||
      !valid_short_desc_feature(form.descriptor1, form.adjective1) ||
      !valid_short_desc_feature(form.descriptor2, form.adjective2))
    return;
  IRDA_APPEARANCE(ch) = form;
  if (form.instance > ch->player_specials->saved.disguise_generation)
    ch->player_specials->saved.disguise_generation = form.instance;
}

/* Shared authoritative labels for web creation; no prompt parsing. */
const char *short_desc_feature_label(struct char_data *ch, int feature)
{
  if ((feature == FEATURE_TYPE_FUR && !is_furry(GET_REAL_RACE(ch))) ||
      (feature == FEATURE_TYPE_HORNS && !has_horns(GET_REAL_RACE(ch))) ||
      (feature == FEATURE_TYPE_HAIR && race_has_no_hair(GET_REAL_RACE(ch))) ||
      (feature == FEATURE_TYPE_SCALES && !has_scales(GET_REAL_RACE(ch)))) return NULL;
  switch (feature)
  {
    case FEATURE_TYPE_EYES: return "Eyes";
    case FEATURE_TYPE_NOSE: return "Nose";
    case FEATURE_TYPE_EARS: return "Ears";
    case FEATURE_TYPE_FACE: return "Face";
    case FEATURE_TYPE_SCAR: return "Scars";
    case FEATURE_TYPE_HAIR: return "Hair";
    case FEATURE_TYPE_BUILD: return "Build";
    case FEATURE_TYPE_COMPLEXION: return "Complexion";
    case FEATURE_TYPE_FUR: return "Fur";
    case FEATURE_TYPE_SKIN: return "Skin color";
    case FEATURE_TYPE_HORNS: return "Horns";
    case FEATURE_TYPE_SCALES: return "Scales";
    default: return NULL;
  }
}

const char *short_desc_adjective_label(int feature, int adjective)
{
  if (adjective < 1) return NULL;
  switch (feature)
  {
    case FEATURE_TYPE_EYES:
      return adjective < (int)(sizeof(eye_descriptions) / sizeof(eye_descriptions[0])) - 1 ? eye_descriptions[adjective] : NULL;
    case FEATURE_TYPE_NOSE:
      return adjective < (int)(sizeof(nose_descriptions) / sizeof(nose_descriptions[0])) - 1 ? nose_descriptions[adjective] : NULL;
    case FEATURE_TYPE_EARS:
      return adjective < (int)(sizeof(ear_descriptions) / sizeof(ear_descriptions[0])) - 1 ? ear_descriptions[adjective] : NULL;
    case FEATURE_TYPE_FACE:
      return adjective < (int)(sizeof(face_descriptions) / sizeof(face_descriptions[0])) - 1 ? face_descriptions[adjective] : NULL;
    case FEATURE_TYPE_SCAR:
      return adjective < (int)(sizeof(scar_descriptions) / sizeof(scar_descriptions[0])) - 1 ? scar_descriptions[adjective] : NULL;
    case FEATURE_TYPE_HAIR:
      return adjective < (int)(sizeof(hair_descriptions) / sizeof(hair_descriptions[0])) - 1 ? hair_descriptions[adjective] : NULL;
    case FEATURE_TYPE_BUILD:
      return adjective < (int)(sizeof(build_descriptions) / sizeof(build_descriptions[0])) - 1 ? build_descriptions[adjective] : NULL;
    case FEATURE_TYPE_COMPLEXION:
      return adjective < (int)(sizeof(complexion_descriptions) / sizeof(complexion_descriptions[0])) - 1 ? complexion_descriptions[adjective] : NULL;
    case FEATURE_TYPE_FUR:
      return adjective < (int)(sizeof(fur_descriptions) / sizeof(fur_descriptions[0])) - 1 ? fur_descriptions[adjective] : NULL;
    case FEATURE_TYPE_SKIN:
      return adjective < (int)(sizeof(skin_descriptions) / sizeof(skin_descriptions[0])) - 1 ? skin_descriptions[adjective] : NULL;
    case FEATURE_TYPE_HORNS:
      return adjective < (int)(sizeof(horn_descriptions) / sizeof(horn_descriptions[0])) - 1 ? horn_descriptions[adjective] : NULL;
    case FEATURE_TYPE_SCALES:
      return adjective < (int)(sizeof(scales_descriptions) / sizeof(scales_descriptions[0])) - 1 ? scales_descriptions[adjective] : NULL;
    default: return NULL;
  }
}

void short_desc_descriptors_menu(struct char_data *ch)
{
  SEND_TO_Q(
      "Please choose a descriptor from the list.  This will determine what kind of feature\r\n"
      "you wish to add to your short description.  Once chosen you will choose a specific\r\n"
      "describing adjective for the feature you chose.\r\n\r\n",
      ch->desc);

  SEND_TO_Q("1)  Describe Eyes\r\n"
            "2)  Describe Nose\r\n"
            "3)  Describe Ears\r\n"
            "4)  Describe Face\r\n"
            "5)  Describe Scars\r\n"
            "6)  Describe Hair\r\n"
            "7)  Describe Build\r\n"
            "8)  Describe Complexion\r\n"
            "9)  Describe Fur\r\n"
            "10) Describe Skin Color\r\n"
            "11) Describe Horns\r\n"
            "12) Describe Scales\r\n"
            "\r\n",
            ch->desc);
}

void short_desc_adjectives_menu(struct char_data *ch, int which_desc)
{
  char buf[100];
  int i = 1;

  SEND_TO_Q("Please choose an adjective to describe the descriptor you just chose.\r\n\r\n",
            ch->desc);

  switch (which_desc)
  {
  case FEATURE_TYPE_FUR:
    while (i < NUM_FUR_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, fur_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_SKIN:
    while (i < NUM_SKIN_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, skin_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_HORNS:
    while (i < NUM_HORNS_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, horn_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_SCALES:
    while (i < NUM_SCALES_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, scales_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_EYES:
    while (i < NUM_EYE_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, eye_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_NOSE:
    while (i < NUM_NOSE_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, nose_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_EARS:
    while (i < NUM_EAR_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s n", i, ear_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_FACE:
    while (i < NUM_FACE_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, face_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_SCAR:
    while (i < NUM_SCAR_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, scar_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_HAIR:
    while (i < NUM_HAIR_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, hair_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_BUILD:
    while (i < NUM_BUILD_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, build_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;

  case FEATURE_TYPE_COMPLEXION:
    while (i < NUM_COMPLEXION_DESCRIPTORS)
    {
      snprintf(buf, sizeof(buf), "%d) %-30s ", i, complexion_descriptions[i]);

      if (i % 2 == 1)
        strcat(buf, "\r\n");

      SEND_TO_Q(buf, ch->desc);
      i++;
    }
    break;
  }

  if (i % 2 == 0)
    SEND_TO_Q("\r\n", ch->desc);

  SEND_TO_Q("\r\n", ch->desc);
}

int count_adjective_types(int which_desc)
{
  int i = 0;

  switch (which_desc)
  {
  case FEATURE_TYPE_FUR:
    while (i < NUM_FUR_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_SKIN:
    while (i < NUM_SKIN_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_HORNS:
    while (i < NUM_HORNS_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_SCALES:
    while (i < NUM_SCALES_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_EYES:
    while (i < NUM_EYE_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_NOSE:
    while (i < NUM_NOSE_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_EARS:
    while (i < NUM_EAR_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_FACE:
    while (i < NUM_FACE_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_SCAR:
    while (i < NUM_SCAR_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_HAIR:
    while (i < NUM_HAIR_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_BUILD:
    while (i < NUM_BUILD_DESCRIPTORS)
      i++;
    break;
  case FEATURE_TYPE_COMPLEXION:
    while (i < NUM_COMPLEXION_DESCRIPTORS)
      i++;
    break;
  }

  return i;
}

void HandleStateGenericsDescsIntro(struct descriptor_data *d, char *arg)
{
  int changeStateTo = STATE(d);
  SEND_TO_Q("Current short description: \tW", d);
  char *tmpdesc = current_short_desc(d->character);
  SEND_TO_Q(tmpdesc, d);
  free(tmpdesc);
  SEND_TO_Q("\tn\r\n\r\n", d);
  short_desc_descriptors_menu(d->character);
  changeStateTo = CON_GEN_DESCS_DESCRIPTORS_1;
  STATE(d) = changeStateTo;
}

void HandleStateGenericDescsDescriptors1(struct descriptor_data *d, char *arg)
{
  if (!*arg || !d || !d->character)
    return;

  int changeStateTo = STATE(d);
  int type = atoi(arg);

  if (type < 1 || type > NUM_FEATURE_TYPES)
  {
    SEND_TO_Q("That number is out of range.  Please choose again.\r\n\r\n", d);
  }
  else if ((type == FEATURE_TYPE_FUR && !is_furry(GET_REAL_RACE(d->character))) ||
           (type == FEATURE_TYPE_HORNS && !has_horns(GET_REAL_RACE(d->character))) ||
           (type == FEATURE_TYPE_HAIR && race_has_no_hair(GET_REAL_RACE(d->character))) ||
           (type == FEATURE_TYPE_SCALES && !has_scales(GET_REAL_RACE(d->character))))
  {
    write_to_output(d, "Your race cannot select that descriptor type.\r\n");
  }
  else
  {
    GET_PC_DESCRIPTOR_1(d->character) = type;
    short_desc_adjectives_menu(d->character, GET_PC_DESCRIPTOR_1(d->character));

    changeStateTo = CON_GEN_DESCS_ADJECTIVES_1;
  }

  STATE(d) = changeStateTo;
}

void HandleStateGenericDescsAdjectives1(struct descriptor_data *d, char *arg)
{
  int changeStateTo = STATE(d);
  int count = count_adjective_types(GET_PC_DESCRIPTOR_1(d->character));

  if (atoi(arg) < 1 || atoi(arg) > count)
  {
    SEND_TO_Q("That number is out of range. Please choose again.\r\n\r\n", d);
  }
  else
  {
    GET_PC_ADJECTIVE_1(d->character) = atoi(arg);

    SEND_TO_Q("\tY(Press enter to continue)\tn", d);
    changeStateTo = CON_GEN_DESCS_MENU;
  }

  STATE(d) = changeStateTo;
}

void HandleStateGenericDescsDescriptors2(struct descriptor_data *d, char *arg)
{
  if (!*arg || !d || !d->character)
    return;

  int changeStateTo = STATE(d);
  int type = atoi(arg);

  if (type < 1 || type > NUM_FEATURE_TYPES)
  {
    SEND_TO_Q("That number is out of range.  Please choose again.\r\n\r\n", d);
  }
  else if ((type == FEATURE_TYPE_FUR && !is_furry(GET_REAL_RACE(d->character))) ||
           (type == FEATURE_TYPE_HORNS && !has_horns(GET_REAL_RACE(d->character))) ||
           (type == FEATURE_TYPE_HAIR && race_has_no_hair(GET_REAL_RACE(d->character))) ||
           (type == FEATURE_TYPE_SCALES && !has_scales(GET_REAL_RACE(d->character))))
  {
    write_to_output(d, "Your race cannot select that descriptor type.\r\n");
  }
  else
  {
    GET_PC_DESCRIPTOR_2(d->character) = atoi(arg);

    short_desc_adjectives_menu(d->character, GET_PC_DESCRIPTOR_2(d->character));

    changeStateTo = CON_GEN_DESCS_ADJECTIVES_2;
  }

  STATE(d) = changeStateTo;
}

void HandleStateGenericDescsAdjectives2(struct descriptor_data *d, char *arg)
{
  int changeStateTo = STATE(d);
  int count = count_adjective_types(GET_PC_DESCRIPTOR_2(d->character));

  if (atoi(arg) < 1 || atoi(arg) > count)
  {
    SEND_TO_Q("That number is out of range. Please choose again.\r\n\r\n", d);
  }
  else
  {
    GET_PC_ADJECTIVE_2(d->character) = atoi(arg);

    SEND_TO_Q("\tY(Press enter to continue)\tn", d);
    changeStateTo = CON_GEN_DESCS_MENU;
  }

  STATE(d) = changeStateTo;
}

void HandleStateGenericDescsMenu(struct descriptor_data *d, char *arg)
{
  int changeStateTo = STATE(d);

  int options = 2;
  SEND_TO_Q("Current short description: \tW", d);
  {
    char *description = current_short_desc(d->character);
    write_to_output(d, "%s", description);
    free(description);
  }
  SEND_TO_Q("\tn\r\n\r\n", d);
  SEND_TO_Q("Are you happy with this short description?\r\n", d);
  SEND_TO_Q("\r\n", d);
  SEND_TO_Q("0) I want to cancel the short description process for now.\r\n", d);
  SEND_TO_Q("1) I'm happy with it and want to save it to my character!\r\n", d);
  SEND_TO_Q("2) I'm not happy with it and want to start over.\r\n", d);

  if (GET_PC_DESCRIPTOR_2(d->character) == 0)
  {
    SEND_TO_Q("3) I'm not done yet, as I want to add a second descriptor.\r\n", d);
    ++options;
  }

  SEND_TO_Q("\r\n", d);

  write_to_output(d, "What would you like to do? (1-%d):", options);

  changeStateTo = CON_GEN_DESCS_MENU_PARSE;
  STATE(d) = changeStateTo;
}

void HandleStateGenericDescsParseMenuChoice(struct descriptor_data *d, char *arg)
{
  int changeStateTo = STATE(d);

  switch (atoi(arg))
  {
  case 0:
    GET_PC_DESCRIPTOR_1(d->character) = 0;
    GET_PC_ADJECTIVE_1(d->character) = 0;
    GET_PC_DESCRIPTOR_2(d->character) = 0;
    GET_PC_ADJECTIVE_2(d->character) = 0;

    /* If forced setup, can't cancel - send back to menu */
    if (d->forced_short_desc_setup)
    {
      SEND_TO_Q("\tcYou cannot cancel - you must set a short description before entering the "
                "game.\r\n\tn",
                d);
      SEND_TO_Q("\tY(Press enter to continue)\tn\r\n", d);
      changeStateTo = CON_GEN_DESCS_INTRO;
    }
    else
    {
      changeStateTo = CON_CHAR_RP_MENU;
      SEND_TO_Q("\tcCharacter short description setting cancelled.\r\n\tn", d);
      show_character_rp_menu(d);
    }
    break;

  case 1:
    SEND_TO_Q("\tcYour character descriptions are complete.\r\n\tn", d);

    /* If this was a forced setup (from game entry), enter the game now */
    if (d->forced_short_desc_setup)
    {
      int load_result;
      d->forced_short_desc_setup = FALSE; /* Clear the flag */

      load_result = enter_player_game(d);
      if (load_result == 3) return;
      send_to_char(d->character, "%s", CONFIG_WELC_MESSG);

      /* Clear their load room if it's not persistant. */
      if (!PLR_FLAGGED(d->character, PLR_LOADROOM))
        GET_LOADROOM(d->character) = NOWHERE;
      save_char(d->character, 0);

      greet_mtrigger(d->character, -1);
      greet_memory_mtrigger(d->character);

      act("$n has entered the game.", TRUE, d->character, 0, 0, TO_ROOM);

      update_player_last_on();

      changeStateTo = CON_PLAYING;

      if (GET_LEVEL(d->character) == 0)
      {
        do_start(d->character);
        newbieEquipment(d->character);
        send_to_char(d->character, "%s", CONFIG_START_MESSG);
      }
      look_at_room(d->character, 0);
      if (has_mail(GET_IDNUM(d->character)))
        send_to_char(d->character, "You have mail waiting.\r\n");
      if (load_result == 2)
      {
        send_to_char(d->character, "\r\n\007You could not afford your rent!\r\n"
                                   "Your possesions have been donated to the Salvation Army!\r\n");
      }
      d->has_prompt = 0;
      REMOVE_BIT_AR(PRF_FLAGS(d->character), PRF_BUILDWALK);

      int x;
      for (x = 0; x < NUM_CASTERS; x++)
        IS_PREPARING(d->character, x) = FALSE;
    }
    else
    {
      /* Normal path - go to RP menu */
      changeStateTo = CON_CHAR_RP_MENU;
      show_character_rp_menu(d);
    }
    break;

  case 2:

    GET_PC_DESCRIPTOR_1(d->character) = 0;
    GET_PC_ADJECTIVE_1(d->character) = 0;
    GET_PC_DESCRIPTOR_2(d->character) = 0;
    GET_PC_ADJECTIVE_2(d->character) = 0;
    changeStateTo = CON_GEN_DESCS_INTRO;
    SEND_TO_Q("\tYPress enter to continue)\tn\r\n", d);
    break;

  case 3:
    if (GET_PC_DESCRIPTOR_2(d->character) == 0)
    {
      changeStateTo = CON_GEN_DESCS_DESCRIPTORS_2;

      SEND_TO_Q("Current short description: \tW", d);
      char *tmpdesc = current_short_desc(d->character);
      SEND_TO_Q(tmpdesc, d);
      free(tmpdesc);
      SEND_TO_Q("\tn\r\n\r\n", d);
      short_desc_descriptors_menu(d->character);

      SEND_TO_Q("\r\n\tY(Press enter to choose your second descriptor)\tn\r\n", d);
    }
    else
    {
      SEND_TO_Q("You have already set your second descriptor. Please choose another option\r\n", d);
    }
    break;

  default:
    SEND_TO_Q("That is not a valid option. Please choose again.\r\n", d);
    break;
  }

  STATE(d) = changeStateTo;
}

/* Borrowed rotating buffers allow several PERS calls in the same expression.
 * Callers retaining a value across subsequent output must copy it. */
char *show_pers(struct char_data *ch, struct char_data *vict)
{
  static char buffers[16][MAX_STRING_LENGTH];
  static unsigned int next_buffer;
  char *desc=NULL, *result;
  if (!ch || !vict || !CAN_SEE(vict, ch))
    return "someone";
  if (!IS_NPC(ch) && ch->destiny_hybrid && ch->player_specials && EPIC_DESTINY(ch).destiny==DESTINY_LYCANTHROPE && EPIC_DESTINY(ch).choices[1].branch>=1 && EPIC_DESTINY(ch).choices[1].branch<=4) {
    static const char *const kinds[]={"", "werebear", "wererat", "weretiger", "werewolf"};
    const char *name;
    if (identity_known(vict,ch)) name=GET_NAME(ch);
    else name=desc=which_desc(vict,ch);
    result=buffers[next_buffer++ % 16];
    snprintf(result,MAX_STRING_LENGTH,"%s (%s hybrid)",name,kinds[EPIC_DESTINY(ch).choices[1].branch]);
    if(name==desc) free(desc);
    return result;
  }
  if (identity_known(vict, ch))
    return GET_NAME(ch);
  desc = which_desc(vict, ch);
  result = buffers[next_buffer++ % 16];
  snprintf(result, MAX_STRING_LENGTH, "%s", desc);
  free(desc);
  return result;
}
