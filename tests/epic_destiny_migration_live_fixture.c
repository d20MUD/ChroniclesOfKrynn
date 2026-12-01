/* Native server migration against private SQL and isolated copies of pfiles. */
#define __wrap_main unused_native_fixture_main
#include "epic_destiny_phase7a_native.c"
#undef __wrap_main
#include "interpreter.h"
static bool fail_pfile_write;
bool __real_durable_file_replace(const char *,const void *,size_t);
bool __wrap_durable_file_replace(const char *path,const void *data,size_t size)
{ return fail_pfile_write ? false : __real_durable_file_replace(path,data,size); }

int __wrap_main(int argc,char **argv)
{
  struct char_data *ch;struct descriptor_data descriptor={0};int race,id,phase,i,old_feats[NUM_FEATS],old_classes[NUM_CLASSES],grants[NUM_FEATS]={0},old_boosts,old_align,old_hp,old_move,old_psp,old_level;int64_t old_exp,ready[11];const char *name;char query[256],input[1]={0};
  struct race_feat_assign *grant;
  MYSQL_RES *rows;MYSQL_ROW row;
  if(argc!=6)return 2;
  name=argv[2];race=atoi(argv[3]);id=atoi(argv[4]);phase=atoi(argv[5]);
  logfile=stderr;CONFIG_CONFFILE="fixture-missing-config";load_config();
  global_lists=create_list();world_events=create_list();event_init();init_lookup_table();
  assign_races();assign_feats();load_class_list();load_weapons();load_armor();mag_assign_spells();
  mob_index=calloc(1,sizeof(*mob_index));top_of_mobt=0;mob_index[0].vnum=1;
  obj_index=calloc(1,sizeof(*obj_index));top_of_objt=0;
  zone_table=calloc(1,sizeof(*zone_table));top_of_zone_table=0;
  world=calloc(1,sizeof(*world));top_of_world=0;world[0].number=900000;world[0].sector_type=SECT_INSIDE;
  player_table=calloc(1,sizeof(*player_table));top_of_p_table=0;player_table[0].name=strdup(name);player_table[0].id=id;
  connection.conn=mysql_init(NULL);assert(connection.conn);
  assert(mysql_real_connect(connection.conn,NULL,"root",NULL,"clan_test",0,argv[1],0));mysql_available=true;
  ch=new_char();GET_PFILEPOS(ch)=0;
  assert(load_char(name,ch)>=0);assert(GET_IDNUM(ch)==id);
  snprintf(query,sizeof(query),"SELECT state FROM epic_destiny_migrations WHERE player_id=%d",id);
  if(phase==2) {
    assert(GET_REAL_RACE(ch)==DL_RACE_HUMAN && EPIC_DESTINY(ch).migration_race==race && EPIC_DESTINY(ch).xp==42000);
    old_boosts=GET_BOOSTS(ch);descriptor.pProtocol=ProtocolCreate();descriptor.character=ch;ch->desc=&descriptor;
    STATE(&descriptor)=CON_RMOTD;real_character_saves=true;nanny(&descriptor,input);
    assert(STATE(&descriptor)==CON_MENU && GET_BOOSTS(ch)==old_boosts);
    assert(!mysql_query(connection.conn,query));rows=mysql_store_result(connection.conn);assert(rows);
    row=mysql_fetch_row(rows);assert(row && !strcmp(row[0],"complete"));mysql_free_result(rows);
    printf("PASS: %s restart acknowledges saved conversion\n",race==RACE_LICH?"Lich":"Vampire");return 0;
  }
  assert(GET_REAL_RACE(ch)==race);
  memcpy(old_feats,ch->char_specials.saved.feats,sizeof(old_feats));
  for(grant=race_list[race].featassign_list;grant;grant=grant->next) ++grants[grant->feat_num];
  old_boosts=GET_BOOSTS(ch);old_align=GET_ALIGNMENT(ch);old_exp=GET_EXP(ch);
  old_level=GET_LEVEL(ch);for(i=0;i<NUM_CLASSES;++i) old_classes[i]=CLASS_LEVEL(ch,i);
  old_hp=GET_HIT(ch);old_move=GET_MOVE(ch);old_psp=GET_PSP(ch);
  descriptor.pProtocol=ProtocolCreate();descriptor.character=ch;ch->desc=&descriptor;STATE(&descriptor)=CON_RMOTD;
  real_character_saves=true;
  if(phase==0) {
    fail_pfile_write=true;nanny(&descriptor,input);
    assert(STATE(&descriptor)==CON_CLOSE && GET_REAL_RACE(ch)==race);
    assert(!mysql_query(connection.conn,query));rows=mysql_store_result(connection.conn);assert(rows);
    row=mysql_fetch_row(rows);assert(row && !strcmp(row[0],"pending"));mysql_free_result(rows);
    printf("PASS: %s interrupted character checkpoint leaves pending journal\n",race==RACE_LICH?"Lich":"Vampire");return 0;
  }
  assert(EPIC_DESTINY(ch).migration_race==race);
  acquisitions_before_failure=2;nanny(&descriptor,input);
  assert(STATE(&descriptor)==CON_MENU && GET_REAL_RACE(ch)==DL_RACE_HUMAN && EPIC_DESTINY(ch).xp==42000);
  assert(GET_BOOSTS(ch)==old_boosts+2 && GET_ALIGNMENT(ch)==old_align && GET_EXP(ch)==old_exp);
  assert(GET_LEVEL(ch)==old_level && EPIC_DESTINY(ch).legacy_below_30==(old_level<30));
  for(i=0;i<NUM_CLASSES;++i) assert(CLASS_LEVEL(ch,i)==old_classes[i]);
  assert(GET_HIT(ch)<=old_hp && GET_MOVE(ch)<=old_move && GET_PSP(ch)<=old_psp);
  for(i=0;i<NUM_FEATS;++i) if(grants[i]) assert(HAS_REAL_FEAT(ch,i)==MAX(0,old_feats[i]-grants[i]));
  memcpy(ready,EPIC_DESTINY(ch).ready,sizeof(ready));
  assert(!mysql_query(connection.conn,query));rows=mysql_store_result(connection.conn);assert(rows);
  row=mysql_fetch_row(rows);assert(row && !strcmp(row[0],"pending"));mysql_free_result(rows);
  acquisitions_before_failure=-1;
  ch=new_char();GET_PFILEPOS(ch)=0;assert(load_char(name,ch)>=0);
  assert(GET_REAL_RACE(ch)==DL_RACE_HUMAN && EPIC_DESTINY(ch).migration_race==race && EPIC_DESTINY(ch).xp==42000);
  assert(GET_BOOSTS(ch)==old_boosts+2 && GET_ALIGNMENT(ch)==old_align && GET_EXP(ch)==old_exp);
  assert(GET_LEVEL(ch)==old_level);
  for(i=0;i<NUM_CLASSES;++i) assert(CLASS_LEVEL(ch,i)==old_classes[i]);
  assert(!memcmp(ready,EPIC_DESTINY(ch).ready,sizeof(ready)));
  printf("PASS: %s retry saves character despite interrupted SQL acknowledgement\n",race==RACE_LICH?"Lich":"Vampire");
  return 0;
}
