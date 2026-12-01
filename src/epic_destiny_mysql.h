#ifndef KRYNN_EPIC_DESTINY_MYSQL_H
#define KRYNN_EPIC_DESTINY_MYSQL_H
#include "epic_destiny_earnings.h"
#include <mariadb/mysql.h>
/* Caller owns the connection. No filesystem writes, no file fallback. */
bool epic_destiny_mysql_load(MYSQL *, int64_t, struct epic_destiny_state *,
    struct epic_destiny_earnings *, uint64_t *revision);
bool epic_destiny_mysql_checkpoint(MYSQL *, int64_t, const struct epic_destiny_state *,
    const struct epic_destiny_earnings *, uint64_t *revision);
bool epic_destiny_mysql_seen(MYSQL *, int64_t, const char *, bool *);
/* Find the first unacknowledged slot intent, without modifying it. */
bool epic_destiny_mysql_archmage_slot_pending(MYSQL *,int64_t,int64_t,bool *,int64_t *,int *);
enum epic_destiny_store_result epic_destiny_mysql_commit(MYSQL *, int64_t,
    struct epic_destiny_state *, const struct epic_destiny_state *,
    struct epic_destiny_earnings *, uint64_t *revision, const char *receipt);
enum epic_destiny_store_result epic_destiny_mysql_respec(MYSQL *,int64_t,
    struct epic_destiny_state *,const struct epic_destiny_state *,
    struct epic_destiny_earnings *,uint64_t *,const char *receipt,const char *purchases);
/* Atomically journal the original pfile and commit the prepared legacy state.
 * This does not edit the pfile or authorize conversion. */
enum epic_destiny_store_result epic_destiny_mysql_migration_begin(MYSQL *,int64_t,
    struct epic_destiny_state *,const struct epic_destiny_state *,
    struct epic_destiny_earnings *,uint64_t *,int target_race,const void *pfile,size_t pfile_size);
/* Read a journal for recovery. Caller frees *pfile when found. */
bool epic_destiny_mysql_migration_read(MYSQL *,int64_t,bool *found,int *source_race,
    int *target_race,bool *complete,void **pfile,size_t *pfile_size);
/* Mark a checked pfile save complete, only for the expected SQL revision. */
bool epic_destiny_mysql_migration_complete(MYSQL *,int64_t,int source_race,
    int target_race,uint64_t revision);
#endif
