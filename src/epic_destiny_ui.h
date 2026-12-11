#ifndef KRYNN_EPIC_DESTINY_UI_H
#define KRYNN_EPIC_DESTINY_UI_H
#include "epic_destiny.h"
#ifndef EPIC_DESTINY_UNDEAD_ENABLED
#define EPIC_DESTINY_UNDEAD_ENABLED 1
#endif
#ifndef EPIC_DESTINY_PHASE_7A_ENABLED
#define EPIC_DESTINY_PHASE_7A_ENABLED 1
#endif
struct char_data;
bool epic_destiny_casting_eligible(struct char_data *,int school,bool offensive);
bool epic_destiny_archmage_slot_eligible(struct char_data *,int casting_class,int circle);
#ifndef EPIC_DESTINY_ALL_PATHS_ENABLED
#define EPIC_DESTINY_ALL_PATHS_ENABLED 0
#endif
#ifndef EPIC_DESTINY_ARCHMAGE_ENABLED
#define EPIC_DESTINY_ARCHMAGE_ENABLED 1
#endif
#ifndef EPIC_DESTINY_MIND_ENABLED
#define EPIC_DESTINY_MIND_ENABLED 1
#endif
#ifndef EPIC_DESTINY_PRIMAL_ENABLED
#define EPIC_DESTINY_PRIMAL_ENABLED 1
#endif
#ifndef EPIC_DESTINY_TRICKSTER_ENABLED
#define EPIC_DESTINY_TRICKSTER_ENABLED 1
#endif
#ifndef EPIC_DESTINY_CREATION_ENABLED
#define EPIC_DESTINY_CREATION_ENABLED 1
#endif
#ifndef EPIC_DESTINY_SEEKER_ENABLED
#define EPIC_DESTINY_SEEKER_ENABLED 1
#endif
/* Independently gated to allow an operator to stage the path if needed. */
#ifndef EPIC_DESTINY_LYCANTHROPE_ENABLED
#define EPIC_DESTINY_LYCANTHROPE_ENABLED 1
#endif
#ifndef EPIC_DESTINY_DEATH_KNIGHT_ENABLED
#define EPIC_DESTINY_DEATH_KNIGHT_ENABLED 1
#endif
int epic_destiny_lookup(const char *);
bool epic_destiny_selectable(int);
void epic_destiny_interface(struct char_data *,const char *);
void epic_destiny_quest_offer(struct char_data *,int race);
const char *epic_destiny_reward_detail(int destiny,int level);
const char *epic_destiny_reward_action(int destiny,int level);
const char *epic_destiny_branch_help(int destiny,int level);
#endif
