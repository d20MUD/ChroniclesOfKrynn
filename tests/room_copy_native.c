#define __wrap_main unused_room_copy_fixture_main
#include "epic_destiny_phase7a_native.c"
#undef __wrap_main
#include "oasis.h"
int __wrap_main(int argc,char **argv)
{
  struct descriptor_data d={0};struct room_direction_data *prior;int i;
  (void)argc;(void)argv;
  logfile=stderr;CONFIG_CONFFILE="fixture-missing-config";load_config();
  world=calloc(1,sizeof(*world));top_of_world=0;
  world[0].name=strdup("Source");world[0].description=strdup("Description");
  world[0].dir_option[NORTH]=calloc(1,sizeof(struct room_direction_data));
  world[0].dir_option[NORTH]->keyword=strdup("door");world[0].dir_option[NORTH]->to_room=42;
  d.olc=calloc(1,sizeof(*d.olc));
  redit_setup_existing(&d,0,QMODE_NONE);
  assert(OLC_ROOM(&d)->dir_option[NORTH] && OLC_ROOM(&d)->dir_option[NORTH]!=world[0].dir_option[NORTH]);
  assert(OLC_ROOM(&d)->dir_option[NORTH]->to_room==42);
  prior=OLC_ROOM(&d)->dir_option[NORTH];prior->to_room=57;
  redit_setup_existing(&d,0,QMODE_QCOPY);
  assert(OLC_ROOM(&d)->dir_option[NORTH]==prior && prior->to_room==57);
  assert(world[0].dir_option[NORTH]->to_room==42);
  assert(!strcmp(OLC_ROOM(&d)->name,"Source"));
  d.olc=calloc(1,sizeof(*d.olc));redit_setup_existing(&d,0,QMODE_QCOPY);
  for(i=0;i<DIR_COUNT;++i) assert(!OLC_ROOM(&d)->dir_option[i]);
  assert(world[0].dir_option[NORTH]->to_room==42);
  puts("PASS: new copies have no exits, editor copies preserve destination exits, normal editing clones exits");return 0;
}
