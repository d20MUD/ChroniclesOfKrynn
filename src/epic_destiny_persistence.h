#ifndef KRYNN_EPIC_DESTINY_PERSISTENCE_H
#define KRYNN_EPIC_DESTINY_PERSISTENCE_H
#include "epic_destiny.h"
#include <stdio.h>

#define EPIC_DESTINY_RECORD_SIZE 4096
#define EPIC_DESTINY_RECEIPT_SIZE 97
/* Canonical, bounded state encoding. Full snapshots are SQL memory streams;
 * pfiles write the progress projection, with temporal fields cleared. */
bool epic_destiny_write(FILE *, const struct epic_destiny_state *);
bool epic_destiny_write_progress(FILE *,const struct epic_destiny_state *);
bool epic_destiny_read(FILE *, const char *header, struct epic_destiny_state *,
    char *error, size_t error_size);
bool epic_destiny_encode(const struct epic_destiny_state *, char *, size_t, size_t *);
uint32_t epic_destiny_state_hash(const struct epic_destiny_state *);

enum epic_destiny_store_result {
  DESTINY_STORE_ERROR = -1, DESTINY_STORE_DUPLICATE = 0,
  DESTINY_STORE_COMMITTED = 1, DESTINY_STORE_PENDING = 2
};
/* MySQL repository commits the state and indexed receipt in one transaction. */
#endif
