/* Scoped target selection for monster area attacks. */
#ifndef MONSTER_AREA_H
#define MONSTER_AREA_H

#include <stddef.h>
#include <stdbool.h>

struct char_data;
struct monster_area_context {
  long *target_ids;
  size_t count;
  int spellnum;
  struct monster_area_context *previous;
};

/* Capture the target and its current party in the caster's room before calling
 * an area spell. End the context even if the caster is extracted (pass NULL). */
bool monster_area_begin(struct char_data *caster, struct char_data *target,
                        int spellnum, struct monster_area_context *context);
void monster_area_end(struct char_data *caster, struct monster_area_context *context);
#endif
