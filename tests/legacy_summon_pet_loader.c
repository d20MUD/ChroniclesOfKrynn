#define __wrap_main unused_native_fixture_main
#include "epic_destiny_phase7a_native.c"
#undef __wrap_main
void load_char_pets(struct char_data *);
bool save_char_pets_checked(struct char_data *);
struct char_data *__wrap_read_mobile(mob_vnum vnum,int type)
{
  struct char_data *mob=new_char();(void)type;
  mob_index[0].vnum=vnum;mob->nr=0;SET_BIT_AR(MOB_FLAGS(mob),MOB_ISNPC);
  mob->player.name=strdup("nightwolf");mob->player.short_descr=strdup("a wolf");
  mob->player.long_descr=strdup("A wolf is here.");mob->player.description=strdup("A wolf.");
  GET_ID(mob)=GET_IDNUM(mob)=999001;GET_LEVEL(mob)=10;
  mob->next=character_list;character_list=mob;add_to_lookup_table(GET_ID(mob),mob);
  return mob;
}
void __wrap_load_mtrigger(struct char_data *mob){(void)mob;}
int __wrap_main(int argc,char **argv)
{
  struct char_data *owner,*pet;struct epic_destiny_state before,next;struct mud_event_data *ev;int phase;
  if(argc!=3)return 2;phase=atoi(argv[2]);fixture_time=1800000000+phase*60;
  logfile=stderr;CONFIG_CONFFILE="fixture-missing-config";load_config();
  global_lists=create_list();world_events=create_list();event_init();init_lookup_table();
  assign_races();assign_feats();load_class_list();load_weapons();load_armor();mag_assign_spells();
  mob_index=calloc(1,sizeof(*mob_index));top_of_mobt=0;obj_index=calloc(1,sizeof(*obj_index));top_of_objt=0;
  zone_table=calloc(1,sizeof(*zone_table));top_of_zone_table=0;
  world=calloc(1,sizeof(*world));top_of_world=0;world[0].number=900000;world[0].sector_type=SECT_INSIDE;
  connection.conn=mysql_init(NULL);assert(connection.conn && mysql_real_connect(connection.conn,NULL,"root",NULL,"clan_test",0,argv[1],0));conn=connection.conn;mysql_available=true;
  owner=fixture(123456,false);epic_destiny_init(&before);
  assert(epic_destiny_prepare_legacy(&before,RACE_VAMPIRE,30,fixture_time,&next));EPIC_DESTINY(owner)=next;
  load_char_pets(owner);
  if (phase<0) {
    assert(owner->player_specials->pet_restore_failed && !owner->followers);
    puts("PASS: failed expiry checkpoint refuses pet restoration and preserves saved rows");
    return 0;
  }
  assert(!owner->player_specials->pet_restore_failed && owner->followers);
  pet=owner->followers->follower;assert(GET_MOB_VNUM(pet)==MOB_CHILDREN_OF_THE_NIGHT_WOLVES);
  assert(pet->epic_summon_expiry==1800000180);
  ev=char_has_mud_event(pet,ePURGEMOB);assert(ev && ev->pEvent);
  assert(event_time(ev->pEvent)==(phase>=3 ? 1 : (180-60*phase)*PASSES_PER_SEC));
  if(phase==2) assert(save_char_pets_checked(owner));
  printf("PASS: legacy pet loaded with durable expiry after %d seconds\n",phase*60);
  return 0;
}
