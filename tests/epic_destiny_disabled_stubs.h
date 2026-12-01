/* Outer destiny service for legacy subsystem fixtures. These tests exercise
 * unenrolled characters. Full earning coverage is in epic_destiny_player.c. */
#ifndef TEST_DESTINY_DISABLED_STUBS_H
#define TEST_DESTINY_DISABLED_STUBS_H
#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "epic_destiny_runtime.h"
void epic_destiny_work_begin(struct char_data *c,int s,int k,int m,int b)
{ (void)c;(void)s;(void)k;(void)m;(void)b; }
void epic_destiny_work_complete(struct char_data *c,int s,int m)
{ (void)c;(void)s;(void)m; }
void epic_destiny_harvest_instant(struct char_data *c,int n) { (void)c;(void)n; }
void epic_destiny_source_action(struct char_data *c,struct char_data *v,int k,struct char_data *a,int n)
{ (void)c;(void)v;(void)k;(void)a;(void)n; }
void epic_destiny_source_support(struct char_data *c,struct char_data *a,int k,int n)
{ (void)c;(void)a;(void)k;(void)n; }
void epic_destiny_bind_death(void *db,struct char_data *v,const char *u)
{ (void)db;(void)v;(void)u; }
void epic_destiny_reserve_expedition(void *db,struct char_data *v,const char *u)
{ (void)db;(void)v;(void)u; }
void epic_destiny_contract_begin(void *d,struct char_data *c,const char *u,int k,int64_t t)
{ (void)d;(void)c;(void)u;(void)k;(void)t; }
bool epic_destiny_clan_receipt(struct char_data *c,struct json_object *r)
{ (void)c;(void)r;return true; }
void epic_destiny_study_purchase(struct char_data *c,int f) { (void)c;(void)f; }
void epic_destiny_study_detail(struct char_data *c,int k,int d,int e) { (void)c;(void)k;(void)d;(void)e; }
#endif
