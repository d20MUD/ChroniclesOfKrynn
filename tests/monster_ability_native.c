#define __wrap_main unused_monster_ability_fixture_main
#include "epic_destiny_phase7a_native.c"
#undef __wrap_main
#include "genmob.h"
#include "oasis.h"
#include "grapple.h"
#include "movement.h"
void update_damage_and_effects_over_time(void);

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
  world=calloc(2,sizeof(*world)); top_of_world=1; world[0].number=900000; world[0].sector_type=SECT_INSIDE;
  world[1].number=900001; world[1].sector_type=SECT_INSIDE;
  world[0].dir_option[NORTH]=calloc(1,sizeof(*world[0].dir_option[NORTH]));
  world[0].dir_option[NORTH]->to_room=1;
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
  {
    struct char_data *leech=fixture(800003,true), *target=fixture(800004,false);
    struct affected_type *bleed;
    {
      struct descriptor_data *d=target->desc;
      char open[]="t", offense[]="1", bleed_menu[]="3", blood_menu[]="4";
      char die6[]="dice 6", die100[]="dice 100", invalid[]="dice 101", quit[]="q", zero[]="dice 0";
      d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=leech; OLC_MODE(d)=MEDIT_MAIN_MENU;
      medit_parse(d,open); medit_parse(d,offense); medit_parse(d,bleed_menu); medit_parse(d,die6);
      assert(leech->monster_bleed.dice==1 && leech->monster_bleed.sides==6);
      medit_parse(d,die100); medit_parse(d,invalid);
      assert(leech->monster_bleed.dice==1 && leech->monster_bleed.sides==100);
      medit_parse(d,quit); medit_parse(d,blood_menu); medit_parse(d,die6);
      assert(leech->monster_blood_drain.dice==1 && leech->monster_blood_drain.sides==6);
      medit_parse(d,zero); assert(!leech->monster_blood_drain.dice);
      free(d->olc); d->olc=NULL;
    }
    leech->monster_attach_chance=100;
    leech->monster_blood_drain.dice=1; leech->monster_blood_drain.sides=1;
    leech->monster_bleed.chance=100; leech->monster_bleed.dice=1; leech->monster_bleed.sides=4;
    {
      char *contents=NULL; size_t length=0; FILE *out=open_memstream(&contents,&length);
      assert(out); assert(write_mobile_espec(1,leech,out)>=0); fclose(out);
      assert(strstr(contents,"MonsterAttach: 100\n"));
      assert(strstr(contents,"MonsterBleed: 100 1 4\n"));
      assert(strstr(contents,"MonsterBloodDrain: 1 1\n")); free(contents);
    }
    monster_attach_hit(leech,target);
    assert(GRAPPLE_TARGET(leech)==target && GRAPPLE_ATTACKER(target)==leech);
    assert(!AFF_FLAGGED(leech,AFF_GRAPPLED) && !AFF_FLAGGED(target,AFF_GRAPPLED));
    assert(grapple_attachment_holds(leech) && grapple_attachment_holds(target));
    grapple_cleanup(leech); grapple_cleanup(target); assert(GRAPPLE_ATTACKER(target)==leech);
    monster_blood_drain_tick(leech); assert(GET_CON(target)==17);
    monster_bleed_hit(leech,target); assert(affected_by_spell(target,AFFECT_MONSTER_BLEED));
    for(bleed=target->affected;bleed && bleed->spell!=AFFECT_MONSTER_BLEED;bleed=bleed->next) {}
    assert(bleed && bleed->modifier==1 && bleed->specific==4 && bleed->duration==-1);
    leech->monster_bleed.sides=2; monster_bleed_hit(leech,target);
    for(bleed=target->affected;bleed && bleed->spell!=AFFECT_MONSTER_BLEED;bleed=bleed->next) {}
    assert(bleed && bleed->specific==4);
    {
      int hp=GET_HIT(target);
      update_damage_and_effects_over_time();
      assert(GET_HIT(target)<hp && GET_CON(target)==16);
    }
    assert(!do_simple_move(target, NORTH, 0) && !do_simple_move(leech, NORTH, 0));
    perform_flee(target); perform_flee(leech);
    assert(IN_ROOM(target)==0 && IN_ROOM(leech)==0);
    assert(grapple_attachment_holds(target) && grapple_attachment_holds(leech));
    clear_grapple(target,leech); assert(!GRAPPLE_TARGET(leech) && !GRAPPLE_ATTACKER(target));
    assert(!grapple_attachment_holds(target) && !grapple_attachment_holds(leech));
    monster_blood_drain_tick(leech); assert(GET_CON(target)==16);
    monster_attach_hit(leech,target); assert(GRAPPLE_ATTACKER(target)==leech);
    char_from_room(target); assert(!GRAPPLE_TARGET(leech) && !GRAPPLE_ATTACKER(target));
    char_to_room(target,0);
    mag_points(30,leech,target,NULL,SPELL_CURE_LIGHT,SAVING_FORT,CAST_SPELL);
    assert(!affected_by_spell(target,AFFECT_MONSTER_BLEED));
    {
      struct descriptor_data *d=target->desc;
      char open_menu[]="t", offense[]="1", clear2[]="delete 2", clear3[]="delete 3", clear4[]="delete 4";
      d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=leech; OLC_MODE(d)=MEDIT_MAIN_MENU;
      medit_parse(d,open_menu); medit_parse(d,offense);
      medit_parse(d,clear2); medit_parse(d,clear3); medit_parse(d,clear4);
      assert(!leech->monster_attach_chance && !leech->monster_bleed.chance &&
             !leech->monster_blood_drain.dice && OLC_VAL(d));
      free(d->olc); d->olc=NULL;
    }
  }
  puts("PASS: ability damage, restorations, serialization, menu deletion, attach, blood drain, bleed and healing");
  return 0;
}
