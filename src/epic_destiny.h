#ifndef KRYNN_EPIC_DESTINY_H
#define KRYNN_EPIC_DESTINY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EPIC_DESTINY_SCHEMA 1
#define EPIC_DESTINY_LEVELS 10
#define EPIC_DESTINY_PATRON_COUNT 120
#define EPIC_DESTINY_CATEGORY_COUNT 10
#define EPIC_DESTINY_DAILY_CAP 1000
#define EPIC_DESTINY_CATEGORY_CAP 250
#define EPIC_DESTINY_MAX_XP INT64_C(385000)
#define EPIC_DESTINY_LEGACY_XP INT64_C(42000)
#define EPIC_DESTINY_MAX_TIME INT64_C(253402300799)

/* Serialized IDs: append; never reorder or reuse. */
enum epic_destiny_id {
  DESTINY_NONE = 0, DESTINY_LICH = 1, DESTINY_VAMPIRE = 2,
  DESTINY_CHAMPION = 3, DESTINY_DIVINE = 4, DESTINY_ARCHMAGE = 5,
  DESTINY_PRIMAL = 6, DESTINY_TRICKSTER = 7, DESTINY_MIND = 8,
  DESTINY_CREATION = 9, DESTINY_SEEKER = 10, DESTINY_DEATH_KNIGHT = 11, DESTINY_LYCANTHROPE = 12, DESTINY_COUNT = 13
};
enum epic_destiny_category {
  DESTINY_COMBAT = 1, DESTINY_HARVESTING = 2, DESTINY_CRAFTING = 3,
  DESTINY_BOUNTIES = 4, DESTINY_HUNTS = 5, DESTINY_QUESTS = 6,
  DESTINY_EXPEDITIONS = 7, DESTINY_LOGISTICS = 8,
  DESTINY_EXPLORATION = 9, DESTINY_CHALLENGES = 10
};
struct epic_destiny_choice {
  int branch;
  int detail;
};
/* Durable state only. No current HP, effects, summon pointers or derived bonuses.
 * ready[level] belongs to the original activation milestone, including upgrades.
 * Choices: printed order in the phase-0 spec. Archmage 1: school=1,
 * universalist=2; detail is native school ID. Archmage 4 slots: native class ID.
 * Primal 1 storm: detail fire=1/cold=2/electricity=3. Seeker 9: discovery ordinal
 * 1/2/3. Seeker 10 second technique: detail technique ID; perfected=2/detail=0. */
struct epic_destiny_state {
  int schema, destiny;
  int64_t xp, enrolled_at, award_sequence;
  struct epic_destiny_choice choices[EPIC_DESTINY_LEVELS + 1];
  int64_t ready[EPIC_DESTINY_LEVELS + 1];
  int deity, divine_energy;
  unsigned char patron_energy[EPIC_DESTINY_PATRON_COUNT]; /* Permanent per-patron choices across respec. */
  char companion_id[33];
  int migration_version, migration_race;
  int64_t migration_credit;
  bool legacy_below_30;
  int64_t feeding;
  int64_t day; /* -1 until the first daily award */
  int daily_total;
  int daily[EPIC_DESTINY_CATEGORY_COUNT + 1];
};
struct epic_destiny_actor {
  bool npc, evil;
  int level;
};
struct epic_destiny_catalog_entry {
  int id;
  const char *name;
  unsigned char branches[EPIC_DESTINY_LEVELS + 1];
};
extern const struct epic_destiny_catalog_entry epic_destiny_catalog[DESTINY_COUNT];
void epic_destiny_init(struct epic_destiny_state *);
int64_t epic_destiny_threshold(int level); /* -1 for invalid level */
int epic_destiny_level(int64_t xp); /* -1 for invalid XP */
int epic_destiny_milestone_id(int destiny, int level); /* 0 if invalid */
bool epic_destiny_valid(const struct epic_destiny_state *, char *error, size_t size);
bool epic_destiny_can_enroll(const struct epic_destiny_state *,
    const struct epic_destiny_actor *, int destiny);
bool epic_destiny_can_earn(const struct epic_destiny_state *,
    const struct epic_destiny_actor *);
bool epic_destiny_has_milestone(const struct epic_destiny_state *, int milestone);
/* Structural availability, including pending choice suppression. Live build,
 * target and cooldown checks belong to the later ability adapters. */
bool epic_destiny_ability_available(const struct epic_destiny_state *, int milestone);
/* Preparations never mutate the original. Persist through the journal before
 * publishing the result. No commands, earning hooks or effects are enabled here. */
bool epic_destiny_prepare_selection(const struct epic_destiny_state *,
    const struct epic_destiny_actor *, int destiny, int64_t now,
    int deity, int divine_energy, struct epic_destiny_state *out);
/* Prepare a legacy race conversion without mutating the character or storage.
 * A caller must independently reconcile ownership, timers and both stores. */
bool epic_destiny_prepare_legacy(const struct epic_destiny_state *current,
    int legacy_race, int character_level, int64_t now, struct epic_destiny_state *out);
/* Map observed legacy cooldowns after ownership/timer provenance is verified.
 * spent[i] means the old ability is still unavailable; expiry[i] is absolute. */
bool epic_destiny_legacy_timers(const struct epic_destiny_state *,int64_t now,
    const bool spent[EPIC_DESTINY_LEVELS+1],const int64_t expiry[EPIC_DESTINY_LEVELS+1],
    struct epic_destiny_state *out);
/* Branch IDs are the permanent 1-based printed choice order in phase 0.
 * Structural validation here; live class/deity prerequisites are validated by
 * future enrollment/choice commands before calling this preparation API. */
bool epic_destiny_prepare_choice(const struct epic_destiny_state *, int level,
    int branch, int detail, struct epic_destiny_state *out);
bool epic_destiny_prepare_xp(const struct epic_destiny_state *,
    const struct epic_destiny_actor *, int category, int64_t amount,
    int64_t occurred_at, int64_t now, struct epic_destiny_state *out, int *credited);
bool epic_destiny_prepare_activation(const struct epic_destiny_state *,int level,int64_t now,
    int seconds,struct epic_destiny_state *);
bool epic_destiny_prepare_respec(const struct epic_destiny_state *,const struct epic_destiny_actor *,
    int destiny,int deity,int energy,struct epic_destiny_state *);
/* Study entitlement is derived from progress, never repeatedly granted. */
int epic_destiny_feat_entitlement(int64_t xp);
bool epic_destiny_study_balance(int earned, int spent, int initial, int bonus,
    int remaining, int *new_spent, int *native_remaining);
#endif
