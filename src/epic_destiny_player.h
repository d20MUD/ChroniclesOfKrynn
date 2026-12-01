#ifndef KRYNN_EPIC_DESTINY_PLAYER_H
#define KRYNN_EPIC_DESTINY_PLAYER_H
#include "epic_destiny_persistence.h"
struct char_data;
#define EPIC_DESTINY(ch) ((ch)->player_specials->saved.epic_destiny)
bool epic_destiny_player_valid(struct char_data *, char *, size_t);
bool epic_destiny_player_restore(struct char_data *, const char *pfile);
bool epic_destiny_archmage_slots_recover(struct char_data *);
bool epic_destiny_player_checkpoint(struct char_data *);
bool epic_destiny_player_seen(struct char_data *,const char *,bool *);
enum epic_destiny_store_result epic_destiny_player_commit(struct char_data *,
    const struct epic_destiny_state *, const char *receipt);
int epic_destiny_player_feat_points(struct char_data *);
bool epic_destiny_player_finish_study(struct char_data *,int initial,int bonus,int remaining);
#endif
