#ifndef KRYNN_EPIC_DESTINY_FEATS_H
#define KRYNN_EPIC_DESTINY_FEATS_H
#include "epic_destiny.h"
#include <stdio.h>
#define DESTINY_FEAT_PICKS 5
#define DESTINY_FEAT_RECORD_SIZE 1024
enum destiny_feat_kind { DESTINY_FEAT_PLAIN, DESTINY_FEAT_COMBAT, DESTINY_FEAT_SCHOOL,
  DESTINY_FEAT_SKILL, DESTINY_FEAT_PRACTICED, DESTINY_FEAT_EPIC_CHOICE, DESTINY_FEAT_SPELL };
struct epic_destiny_feat_pick { int feat, rank, kind, detail, detail2; };
struct char_data;
bool epic_destiny_feat_picks_valid(const struct epic_destiny_feat_pick *,int spent);
bool epic_destiny_feat_picks_encode(const struct epic_destiny_feat_pick *,int,char *,size_t);
bool epic_destiny_feat_picks_decode(const char *,struct epic_destiny_feat_pick *,int *);
bool epic_destiny_feat_read_pick(const char *,int *index,struct epic_destiny_feat_pick *);
void epic_destiny_study_purchase(struct char_data *,int feat);
void epic_destiny_study_detail(struct char_data *,int kind,int detail,int detail2);
bool epic_destiny_study_picks_commit(struct char_data *);
bool epic_destiny_respec_recover(struct char_data *);
void epic_destiny_respec_command(struct char_data *,const char *);
#endif
