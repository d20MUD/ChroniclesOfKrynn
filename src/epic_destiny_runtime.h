#ifndef KRYNN_EPIC_DESTINY_RUNTIME_H
#define KRYNN_EPIC_DESTINY_RUNTIME_H
#include "epic_destiny_earnings.h"
struct char_data;
struct json_object;
#define DESTINY_EARN(ch) ((ch)->player_specials->saved.destiny_earnings)
int64_t epic_destiny_now(void);
bool epic_destiny_flush(struct char_data *);
bool epic_destiny_queue(struct char_data *, const struct epic_destiny_event *);
void epic_destiny_work_begin(struct char_data *, int slot, int category, int method, int baseline);
void epic_destiny_work_complete(struct char_data *, int slot, int method);
void epic_destiny_harvest_instant(struct char_data *, int base_yield);
void epic_destiny_quest_begin(struct char_data *, int slot);
void epic_destiny_quest_complete(struct char_data *, int slot, int vnum, int tier);
void epic_destiny_mission_begin(struct char_data *);
void epic_destiny_mission_complete(struct char_data *, int template_id, int difficulty);
void epic_destiny_source_action(struct char_data *, struct char_data *, int kind, struct char_data *, int amount);
void epic_destiny_source_support(struct char_data *, struct char_data *, int kind, int amount);
void epic_destiny_prepare_death(struct char_data *,struct char_data *);
void epic_destiny_bind_death(void *,struct char_data *,const char *);
void epic_destiny_source_death(struct char_data *, struct char_data *);
void epic_destiny_source_forget(struct char_data *);
void epic_destiny_hunt_complete(struct char_data *, struct char_data *);
void epic_destiny_reserve_expedition(void *db, struct char_data *, const char *event_uid);
void epic_destiny_contract_begin(void *,struct char_data *,const char *,int,int64_t);
bool epic_destiny_clan_receipt(struct char_data *, struct json_object *);
void epic_destiny_earnings_tick(void);
void epic_destiny_progress(struct char_data *);
#ifdef EPIC_DESTINY_EARNINGS_TEST
extern int64_t epic_destiny_test_now;
#endif
#endif
