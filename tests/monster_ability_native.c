#define __wrap_main unused_monster_ability_fixture_main
#include "epic_destiny_phase7a_native.c"
#undef __wrap_main
#include "genmob.h"
#include "oasis.h"

int __wrap_main(int argc, char **argv)
{
  struct char_data *mob, *vict;
  struct affected_type *af;
  int tries;
  (void)argc; (void)argv;
  logfile=stderr; CONFIG_CONFFILE="fixture-missing-config"; load_config();
  global_lists=create_list(); world_events=create_list(); event_init(); init_lookup_table();
  assign_races(); assign_feats(); load_class_list(); load_weapons(); load_armor(); mag_assign_spells();
  mob_index=calloc(1,sizeof(*mob_index)); top_of_mobt=0; mob_index[0].vnum=1;
  obj_index=calloc(1,sizeof(*obj_index)); top_of_objt=0;
  zone_table=calloc(1,sizeof(*zone_table)); top_of_zone_table=0;
  world=calloc(1,sizeof(*world)); top_of_world=0; world[0].number=900000; world[0].sector_type=SECT_INSIDE;
  mob=fixture(800001,true); vict=fixture(800002,false);
  mob->monster_ability_damage.ability=1; mob->monster_ability_damage.chance=0;
  mob->monster_ability_damage.die=1; mob->monster_ability_damage.dc=100;
  mob->monster_ability_damage.save=SAVING_FORT;
  monster_ability_damage_hit(mob,vict); assert(!affected_by_spell(vict,AFFECT_MONSTER_ABILITY_DAMAGE));
  mob->monster_ability_damage.chance=100;
  for(tries=0; tries<50 && !affected_by_spell(vict,AFFECT_MONSTER_ABILITY_DAMAGE); tries++)
    monster_ability_damage_hit(mob,vict);
  assert(affected_by_spell(vict,AFFECT_MONSTER_ABILITY_DAMAGE));
  assert(GET_STR(vict)==17);
  for(tries=0; tries<50 && GET_STR(vict)==17; tries++) monster_ability_damage_hit(mob,vict);
  assert(GET_STR(vict)==16);
  for(af=vict->affected;af && af->spell!=AFFECT_MONSTER_ABILITY_DAMAGE;af=af->next) {}
  assert(af && af->modifier==-2); af->duration=0; affect_update();
  assert(GET_STR(vict)==17 && affected_by_spell(vict,AFFECT_MONSTER_ABILITY_DAMAGE));
  for(af=vict->affected;af && af->spell!=AFFECT_MONSTER_ABILITY_DAMAGE;af=af->next) {}
  assert(af); af->duration=0; affect_update(); assert(GET_STR(vict)==18);
  mob->monster_ability_damage.drain=1;
  for(tries=0; tries<50 && !affected_by_spell(vict,AFFECT_MONSTER_ABILITY_DRAIN); tries++)
    monster_ability_damage_hit(mob,vict);
  assert(GET_STR(vict)==17 && affected_by_spell(vict,AFFECT_MONSTER_ABILITY_DRAIN));
  affect_update(); assert(GET_STR(vict)==17);
  mag_unaffects(30,mob,vict,NULL,SPELL_LESSER_RESTORATION,0,CAST_SPELL);
  assert(GET_STR(vict)==18 && !affected_by_spell(vict,AFFECT_MONSTER_ABILITY_DRAIN));
  mob->monster_ability_damage.drain=0;
  for(tries=0; tries<50 && !affected_by_spell(vict,AFFECT_MONSTER_ABILITY_DAMAGE); tries++)
    monster_ability_damage_hit(mob,vict);
  mob->monster_ability_damage.drain=1;
  mob->monster_ability_damage.ability=2;
  for(tries=0; tries<50 && !affected_by_spell(vict,AFFECT_MONSTER_ABILITY_DRAIN); tries++)
    monster_ability_damage_hit(mob,vict);
  assert(GET_STR(vict)==17 && GET_DEX(vict)==17);
  mag_unaffects(30,mob,vict,NULL,SPELL_RESTORATION,0,CAST_SPELL);
  assert(GET_STR(vict)==18 && GET_DEX(vict)==18);
  {
    char *contents=NULL; size_t length=0; FILE *out=open_memstream(&contents,&length);
    assert(out); assert(write_mobile_espec(1,mob,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterAbilityDamage: 2 100 1 0 100 1\n")); free(contents);
  }
  {
    struct descriptor_data *d=vict->desc;
    char open_menu[]="t", offense[]="1", invalid[]="delete 2", clear[]="delete 1 ";
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=mob; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open_menu); medit_parse(d,offense);
    medit_parse(d,invalid); assert(mob->monster_ability_damage.ability==2 && OLC_VAL(d)==0);
    medit_parse(d,clear);
    assert(mob->monster_ability_damage.ability==0 && mob->monster_ability_damage.chance==0 &&
           mob->monster_ability_damage.die==0 && mob->monster_ability_damage.dc==0 && OLC_VAL(d));
    free(d->olc); d->olc=NULL;
  }
  puts("PASS: proc chance, stacking, gradual healing, drain, both restorations and mob serialization and medit deletion");
  return 0;
}
