#define __wrap_main unused_destiny_description_main
#include "epic_destiny_phase7a_native.c"
#undef __wrap_main
#include "char_descs.h"
#include "constants.h"
int __wrap_main(int argc,char **argv)
{
 struct char_data *ch;char *baseline,*text; (void)argc;(void)argv;
 logfile=stderr;CONFIG_CONFFILE="fixture-missing-config";load_config();
 global_lists=create_list();world_events=create_list();event_init();init_lookup_table();assign_races();assign_feats();load_class_list();load_weapons();load_armor();mag_assign_spells();
 zone_table=calloc(1,sizeof(*zone_table));top_of_zone_table=0;
 world=calloc(1,sizeof(*world));top_of_world=0;world[0].number=900000;world[0].sector_type=SECT_INSIDE;
 ch=fixture(801,false);EPIC_DESTINY(ch).schema=EPIC_DESTINY_SCHEMA;
 baseline=current_short_desc(ch);
 EPIC_DESTINY(ch).destiny=DESTINY_LICH;text=current_short_desc(ch);assert(strstr(text," lich") && !strstr(text,character_ages[GET_CH_AGE(ch)]));free(text);
 EPIC_DESTINY(ch).destiny=DESTINY_DEATH_KNIGHT;text=current_true_desc(ch);assert(strstr(text," death knight") && !strstr(text,character_ages[GET_CH_AGE(ch)]));free(text);
 EPIC_DESTINY(ch).destiny=DESTINY_VAMPIRE;text=current_short_desc(ch);assert(!strcmp(text,baseline));free(text);
 EPIC_DESTINY(ch).destiny=DESTINY_LICH;GET_DISGUISE_RACE(ch)=RACE_WOLF;text=current_short_desc(ch);assert(!strstr(text," lich"));free(text);
 free(baseline);puts("PASS: Lich and Death Knight descriptions omit age; Vampire and altered appearances remain unchanged");return 0;
}
