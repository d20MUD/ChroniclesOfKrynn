#ifndef KRYNN_EPIC_DESTINY_EARNINGS_H
#define KRYNN_EPIC_DESTINY_EARNINGS_H
#include "epic_destiny_persistence.h"
#define DESTINY_PENDING_MAX 16
#define DESTINY_WORK_SLOTS 3
#define DESTINY_QUEST_SLOTS 4
/* Slot 0: new crafting/harvesting, 1: legacy timed crafting, 2: supply contract. */
struct epic_destiny_work {
  char uid[33];
  int category, method, seconds;
  int64_t started, completed;
};
struct epic_destiny_event {
  char receipt[EPIC_DESTINY_RECEIPT_SIZE];
  int category, amount;
  int64_t started, occurred;
};
struct epic_destiny_earnings {
  struct epic_destiny_work work[DESTINY_WORK_SLOTS];
  int64_t quests[DESTINY_QUEST_SLOTS], mission;
  unsigned int count;
  struct epic_destiny_event pending[DESTINY_PENDING_MAX];
};
struct epic_destiny_category_rule {
  int id, cap;
  const char *name, *activities;
};
extern const struct epic_destiny_category_rule epic_destiny_categories[11];
int epic_destiny_activity_weight(int category, int tier, int baseline_seconds);
bool epic_destiny_event_valid(const struct epic_destiny_event *);
bool epic_destiny_earnings_valid(const struct epic_destiny_earnings *);
bool epic_destiny_earnings_write(FILE *, const struct epic_destiny_earnings *);
bool epic_destiny_earnings_read(FILE *, const char *, struct epic_destiny_earnings *);
const char *epic_destiny_reward_name(int destiny, int level);
#endif
