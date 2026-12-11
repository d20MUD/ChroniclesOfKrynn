#define __wrap_main unused_monster_ability_fixture_main
#define __wrap_write_to_output unused_monster_output_wrapper
#include "epic_destiny_phase7a_native.c"
#undef __wrap_main
#undef __wrap_write_to_output
static char captured_preset_output[32768];
static int capture_preset_output;
static int intercept_petrify_death, observed_petrify_death;
void __real_die(struct char_data *ch, struct char_data *killer);
void __wrap_die(struct char_data *ch, struct char_data *killer)
{ if (intercept_petrify_death) { observed_petrify_death++; return; } __real_die(ch,killer); }
size_t __wrap_write_to_output(struct descriptor_data *d, const char *fmt, ...)
{
  va_list ap; size_t used; int written; (void)d;
  if (!capture_preset_output) return 0;
  used=strlen(captured_preset_output);
  va_start(ap,fmt); written=vsnprintf(captured_preset_output+used,sizeof(captured_preset_output)-used,fmt,ap); va_end(ap);
  return written>0 ? (size_t)written : 0;
}
#include "genmob.h"
#include "act.h"
#include "interpreter.h"
#include "oasis.h"
#include "grapple.h"
#include "movement.h"
#include "movement_validation.h"
#include "mob_act.h"
#include "mob_spells.h"
#include "actions.h"
#include "monster_area.h"
#include <sys/stat.h>
int can_sneak_attack(struct char_data *, struct char_data *);
int damage_handling(struct char_data *,struct char_data *,int,int,int,int);
bool concentration_check(struct char_data *,int);
void update_damage_and_effects_over_time(void);
void perform_dispel(struct char_data *,struct char_data *,struct obj_data *,int);

static void select_monster_preset(struct descriptor_data *d, char *choice)
{
  char yes[]="yes";
  medit_parse(d,choice);
  medit_parse(d,yes);
}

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
  {
    char empty[]="";
    do_blindfold(vict,empty,0,0);
    assert(affected_by_spell(vict,AFFECT_BLINDFOLD) && AFF_FLAGGED(vict,AFF_BLIND));
    mob->monster_gaze.chance=100; mob->monster_gaze.dc=100; mob->monster_gaze.duration=3; FIGHTING(mob)=vict;
    for (tries=0;tries<20;tries++) monster_gaze_round(mob);
    assert(!affected_by_spell(vict,SPELL_FEAR));
    remove_any_spell_with_aff_flag(mob,vict,AFF_BLIND,FALSE);
    assert(affected_by_spell(vict,AFFECT_BLINDFOLD) && AFF_FLAGGED(vict,AFF_BLIND));
    do_unblindfold(vict,empty,0,0);
    assert(!affected_by_spell(vict,AFFECT_BLINDFOLD) && !AFF_FLAGGED(vict,AFF_BLIND));
    FIGHTING(mob)=NULL; memset(&mob->monster_gaze,0,sizeof(mob->monster_gaze));
  }

  {
    char empty[]="", blocked[]="look", suicide[]="suicide", confirm[]="suicide confirm", cancel[]="no";
    struct char_data *observer=fixture(898888,true);
    mob->monster_petrify.method=3; mob->monster_petrify.chance=100;
    mob->monster_petrify.save=SAVING_FORT; mob->monster_petrify.dc=100;
    assert(set_fighting(mob,vict)); assert(set_fighting(vict,mob));
    assert(set_fighting(observer,vict));
    for (tries=0;tries<100 && !AFF_FLAGGED(vict,AFF_PETRIFIED);tries++) monster_petrify_hit(mob,vict);
    assert(AFF_FLAGGED(vict,AFF_PETRIFIED) && affected_by_spell(vict,AFFECT_MONSTER_PETRIFIED));
    assert(!FIGHTING(vict) && !FIGHTING(mob) && !FIGHTING(observer));
    assert(!set_fighting(vict,mob) && perform_attacks(vict,0,0)==0);
    assert(!is_action_available(vict,atSTANDARD,FALSE) && !attack_of_opportunity(vict,mob,0));
    assert(!perform_move(vict,NORTH,0));
    assert(apply_damage_reduction_typed(mob,vict,30,ATTACK_TYPE_PRIMARY,DAM_BLUDGEON)==20);
    command_interpreter(vict,blocked); assert(AFF_FLAGGED(vict,AFF_PETRIFIED));
    intercept_petrify_death=1; observed_petrify_death=0;
    command_interpreter(vict,confirm); assert(!observed_petrify_death);
    command_interpreter(vict,suicide); assert(vict->char_specials.petrify_suicide_pending);
    command_interpreter(vict,cancel); assert(!vict->char_specials.petrify_suicide_pending);
    command_interpreter(vict,confirm); assert(!observed_petrify_death);
    command_interpreter(vict,suicide); command_interpreter(vict,confirm); assert(observed_petrify_death==1);
    intercept_petrify_death=0;
    remove_any_spell_with_aff_flag(mob,vict,AFF_PARALYZED,FALSE);
    for (tries=0;tries<5;tries++) perform_dispel(mob,vict,NULL,SPELL_GREATER_DISPELLING);
    mag_unaffects(30,mob,vict,NULL,SPELL_HEAL,SAVING_FORT,CAST_INNATE);
    assert(AFF_FLAGGED(vict,AFF_PETRIFIED));
    call_magic(mob,vict,NULL,SPELL_FLESH_TO_STONE,0,30,CAST_INNATE);
    assert(!AFF_FLAGGED(vict,AFF_PETRIFIED));
    for (tries=0;tries<100 && !AFF_FLAGGED(vict,AFF_PETRIFIED);tries++) monster_petrify_hit(mob,vict);
    assert(AFF_FLAGGED(vict,AFF_PETRIFIED));
    call_magic(mob,vict,NULL,SPELL_WISH,0,30,CAST_INNATE);
    assert(!AFF_FLAGGED(vict,AFF_PETRIFIED));
    mob->monster_petrify.method=1; do_blindfold(vict,empty,0,0);
    assert(set_fighting(mob,vict));
    for (tries=0;tries<20;tries++) monster_petrify_round(mob);
    assert(!AFF_FLAGGED(vict,AFF_PETRIFIED));
    do_unblindfold(vict,empty,0,0);
    for (tries=0;tries<100 && !AFF_FLAGGED(vict,AFF_PETRIFIED);tries++) monster_petrify_round(mob);
    assert(AFF_FLAGGED(vict,AFF_PETRIFIED));
    mag_unaffects(30,mob,vict,NULL,SPELL_WISH,SAVING_FORT,CAST_INNATE);
    memset(&mob->monster_petrify,0,sizeof(mob->monster_petrify));
  }
  {
    struct descriptor_data *d=vict->desc; char open[]="t", offense[]="1", ability[]="41", method[]="method 2", chance[]="chance 65", save[]="save 2", dc[]="dc 24", quit[]="q", del[]="delete 41";
    char *contents=NULL; size_t length=0; FILE *out;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=mob; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense); medit_parse(d,ability); medit_parse(d,method);
    medit_parse(d,chance); medit_parse(d,save); medit_parse(d,dc); medit_parse(d,quit);
    assert(mob->monster_petrify.method==2 && mob->monster_petrify.chance==65 && mob->monster_petrify.save==2 && mob->monster_petrify.dc==24);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,mob,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterPetrify: 2 65 2 24\n")); free(contents);
    medit_parse(d,del); assert(!mob->monster_petrify.method); free(d->olc); d->olc=NULL;
  }
  {
    struct descriptor_data *d=vict->desc;
    char open[]="t", offense[]="1", gaze[]="18", grab[]="19", heat[]="20", mastery[]="21";
    char chance[]="chance 100", dc[]="dc 100", duration[]="duration 3", die[]="die 6", enabled[]="enabled 1", quit[]="q", clear[]="delete 20";
    char *contents=NULL; size_t length=0; FILE *out;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=mob; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense); medit_parse(d,gaze); medit_parse(d,chance);
    medit_parse(d,dc); medit_parse(d,duration); medit_parse(d,quit);
    medit_parse(d,grab); medit_parse(d,chance); medit_parse(d,quit);
    medit_parse(d,heat); medit_parse(d,die); medit_parse(d,quit);
    medit_parse(d,mastery); medit_parse(d,enabled); medit_parse(d,quit);
    assert(mob->monster_gaze.chance==100 && mob->monster_gaze.dc==100 && mob->monster_gaze.duration==3);
    assert(mob->monster_grab_chance==100 && mob->monster_heat_die==6 && mob->monster_multiweapon_mastery);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,mob,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterGaze: 100 100 3\n") && strstr(contents,"MonsterGrab: 100\n") &&
           strstr(contents,"MonsterHeat: 6\n") && strstr(contents,"MonsterMultiweaponMastery: 1\n")); free(contents);
    assert(dual_wielding_penalty(mob,FALSE)==0 && dual_wielding_penalty(mob,TRUE)==0);
    FIGHTING(mob)=vict;
    for (tries=0; tries<50 && !affected_by_spell(vict,SPELL_FEAR); tries++) monster_gaze_round(mob);
    assert(affected_by_spell(vict,SPELL_FEAR)); affect_from_char(vict,SPELL_FEAR); FIGHTING(mob)=NULL;
    medit_parse(d,clear); assert(!mob->monster_heat_die);
    mob->monster_grab_chance=mob->monster_multiweapon_mastery=0; memset(&mob->monster_gaze,0,sizeof(mob->monster_gaze));
    free(d->olc); d->olc=NULL;
  }
  {
    struct descriptor_data *d=vict->desc;
    char open[]="t", offense[]="1", natural[]="22", paralysis[]="23", quit[]="q";
    char bite[]="bite 1", claw[]="claw 2", gore[]="gore 1", invalid[]="claw 5";
    char chance[]="chance 100", dc[]="dc 100", duration[]="duration 3", recharge[]="recharge 5";
    char clear_natural[]="delete 22", clear_paralysis[]="delete 23";
    char *contents=NULL; size_t length=0; FILE *out;
    time_t first_ready;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=mob; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense); medit_parse(d,natural);
    medit_parse(d,bite); medit_parse(d,claw); medit_parse(d,gore); medit_parse(d,invalid); medit_parse(d,quit);
    medit_parse(d,paralysis); medit_parse(d,chance); medit_parse(d,dc); medit_parse(d,duration); medit_parse(d,recharge); medit_parse(d,quit);
    assert(mob->monster_natural.bite==1 && mob->monster_natural.claw==2 && mob->monster_natural.gore==1);
    assert(mob->monster_paralysis.chance==100 && mob->monster_paralysis.recharge==5);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,mob,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterNatural: 1 2 1\n") && strstr(contents,"MonsterParalysis: 100 100 3 5\n")); free(contents);
    assert(perform_attacks(mob,1,0)==4);
    FIGHTING(mob)=vict; GET_ATTACKS_THIS_ROUND(mob)=0;
    perform_attacks(mob,0,1); assert(GET_ATTACKS_THIS_ROUND(mob)==2);
    perform_attacks(mob,0,2); assert(GET_ATTACKS_THIS_ROUND(mob)==3);
    perform_attacks(mob,0,3); assert(GET_ATTACKS_THIS_ROUND(mob)==4);
    FIGHTING(mob)=NULL; GET_ATTACKS_THIS_ROUND(mob)=0;
    mob->char_specials.monster_paralysis_ready=0;
    if (AFF_FLAGGED(vict,AFF_PARALYZED)) affect_from_char(vict,AFFECT_MONSTER_PARALYSIS);
    SET_BIT_AR(AFF_FLAGS(vict),AFF_FREE_MOVEMENT); monster_paralysis_hit(mob,vict);
    assert(!mob->char_specials.monster_paralysis_ready && !AFF_FLAGGED(vict,AFF_PARALYZED));
    REMOVE_BIT_AR(AFF_FLAGS(vict),AFF_FREE_MOVEMENT);
    monster_paralysis_hit(mob,vict); first_ready=mob->char_specials.monster_paralysis_ready;
    assert(first_ready==fixture_time+30);
    if (AFF_FLAGGED(vict,AFF_PARALYZED)) affect_from_char(vict,AFFECT_MONSTER_PARALYSIS);
    monster_paralysis_hit(mob,vict); assert(!AFF_FLAGGED(vict,AFF_PARALYZED));
    assert(mob->char_specials.monster_paralysis_ready==first_ready);
    fixture_time+=30; monster_paralysis_hit(mob,vict);
    assert(mob->char_specials.monster_paralysis_ready==fixture_time+30);
    if (AFF_FLAGGED(vict,AFF_PARALYZED)) affect_from_char(vict,AFFECT_MONSTER_PARALYSIS);
    fixture_time-=30; mob->char_specials.monster_paralysis_ready=0;
    {
      struct affected_type paralysis;
      int cures[]={SPELL_REMOVE_PARALYSIS,SPELL_HEAL}; int j;
      for (j=0;j<2;j++) {
        new_affect(&paralysis); paralysis.spell=AFFECT_MONSTER_PARALYSIS; paralysis.duration=3;
        SET_BIT_AR(paralysis.bitvector,AFF_PARALYZED); affect_to_char(vict,&paralysis);
        mag_unaffects(30,mob,vict,NULL,cures[j],0,CAST_SPELL);
        assert(!affected_by_spell(vict,AFFECT_MONSTER_PARALYSIS) && !AFF_FLAGGED(vict,AFF_PARALYZED));
        affect_total(vict); assert(!AFF_FLAGGED(vict,AFF_PARALYZED));
      }
      new_affect(&paralysis); paralysis.spell=AFFECT_MONSTER_PARALYSIS; paralysis.duration=3;
      SET_BIT_AR(paralysis.bitvector,AFF_PARALYZED); affect_to_char(vict,&paralysis);
      remove_any_spell_with_aff_flag(mob,vict,AFF_PARALYZED,FALSE);
      assert(!affected_by_spell(vict,AFFECT_MONSTER_PARALYSIS) && !AFF_FLAGGED(vict,AFF_PARALYZED));
      for (j=0;j<2;j++) {
        int freedom=j ? PSIONIC_SLIP_THE_BONDS : SPELL_FREE_MOVEMENT;
        new_affect(&paralysis); paralysis.spell=AFFECT_MONSTER_PARALYSIS; paralysis.duration=3;
        SET_BIT_AR(paralysis.bitvector,AFF_PARALYZED); affect_to_char(vict,&paralysis);
        mag_affects(30,mob,vict,NULL,freedom,SAVING_FORT,CAST_SPELL,0);
        assert(AFF_FLAGGED(vict,AFF_FREE_MOVEMENT));
        assert(!affected_by_spell(vict,AFFECT_MONSTER_PARALYSIS) && !AFF_FLAGGED(vict,AFF_PARALYZED));
        affect_from_char(vict,freedom); affect_total(vict); assert(!AFF_FLAGGED(vict,AFF_PARALYZED));
      }
      {
        struct char_data *patient=fixture(800098,true);
        struct char_perk_data perk={0};
        perk.perk_id=PERK_CLERIC_RESTORATIVE_TOUCH;
        vict->player_specials->saved.perks=&perk;
        new_affect(&paralysis); paralysis.spell=AFFECT_MONSTER_PARALYSIS; paralysis.duration=3;
        SET_BIT_AR(paralysis.bitvector,AFF_PARALYZED); affect_to_char(patient,&paralysis);
        GET_HIT(patient)-=100;
        mag_points(30,vict,patient,NULL,SPELL_CURE_LIGHT,SAVING_FORT,CAST_SPELL);
        assert(!affected_by_spell(patient,AFFECT_MONSTER_PARALYSIS) && !AFF_FLAGGED(patient,AFF_PARALYZED));
        affect_total(patient); assert(!AFF_FLAGGED(patient,AFF_PARALYZED));
        vict->player_specials->saved.perks=NULL;
      }
      {
        struct char_data *immune=fixture(800099,true);
        SET_BIT_AR(MOB_FLAGS(immune),MOB_NOPARALYZE);
        monster_paralysis_hit(mob,immune);
        assert(!mob->char_specials.monster_paralysis_ready && !AFF_FLAGGED(immune,AFF_PARALYZED));
      }
    }
    medit_parse(d,clear_natural); medit_parse(d,clear_paralysis);
    assert(!mob->monster_natural.bite && !mob->monster_natural.claw && !mob->monster_natural.gore && !mob->monster_paralysis.chance);
    free(d->olc); d->olc=NULL;
  }
  {
    struct descriptor_data *d=vict->desc;
    char open[]="t", offense[]="1", poison[]="24", type[]="type 26", contact[]="delivery 1";
    char chance[]="chance 100", save[]="save 2", dc[]="dc 100", quit[]="q", clear[]="delete 24";
    char help[]="help 26", bad_help[]="help 999", bad_args[]="help 26 extra";
    char *contents=NULL; size_t length=0; FILE *out;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=mob; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense); medit_parse(d,poison); medit_parse(d,type);
    medit_parse(d,contact); medit_parse(d,chance); medit_parse(d,save); medit_parse(d,dc);
    medit_parse(d,help); medit_parse(d,bad_help); medit_parse(d,bad_args);
    assert(mob->monster_poison.type==26 && mob->monster_poison.dc==100);
    medit_parse(d,quit);
    assert(mob->monster_poison.type==26 && mob->monster_poison.delivery==1 && mob->monster_poison.save==SAVING_WILL);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,mob,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterPoison: 26 1 100 2 100\n")); free(contents);
    for (tries=0;tries<100 && !affected_by_spell(vict,POISON_TYPE_GREENBLOOD);tries++) monster_poison_hit(mob,vict);
    assert(affected_by_spell(vict,POISON_TYPE_GREENBLOOD) && AFF_FLAGGED(vict,AFF_POISON));
    mag_unaffects(30,mob,vict,NULL,SPELL_REMOVE_POISON,0,CAST_SPELL);
    assert(!affected_by_spell(vict,POISON_TYPE_GREENBLOOD) && !AFF_FLAGGED(vict,AFF_POISON));
    {
      struct char_data *immune=fixture(800097,true);
      MOB_SET_FEAT(immune,FEAT_POISON_IMMUNITY,1);
      monster_poison_hit(mob,immune);
      assert(!affected_by_spell(immune,POISON_TYPE_GREENBLOOD));
    }
    /* An unarmed strike against a contact-poisoned monster exposes the attacker;
     * injury poison does not retaliate. */
    FIGHTING(vict)=mob; mob->monster_poison.delivery=2;
    for (tries=0;tries<10;tries++) perform_natural_attack(vict,0,0,ATTACK_TYPE_PRIMARY_EVO_BITE,1,FALSE);
    assert(!affected_by_spell(vict,POISON_TYPE_GREENBLOOD));
    mob->monster_poison.delivery=1;
    for (tries=0;tries<100 && !affected_by_spell(vict,POISON_TYPE_GREENBLOOD);tries++)
      perform_natural_attack(vict,0,0,ATTACK_TYPE_PRIMARY_EVO_BITE,1,FALSE);
    assert(affected_by_spell(vict,POISON_TYPE_GREENBLOOD));
    mag_unaffects(30,mob,vict,NULL,SPELL_REMOVE_POISON,0,CAST_SPELL);
    FIGHTING(vict)=NULL;
    mob->monster_poison.type=POISON_TYPE_SPIDER_NORMAL-POISON_TYPE_START+1;
    for (tries=0;tries<100 && !affected_by_spell(vict,POISON_TYPE_SPIDER_NORMAL);tries++) monster_poison_hit(mob,vict);
    assert(affected_by_spell(vict,POISON_TYPE_SPIDER_NORMAL) && AFF_FLAGGED(vict,AFF_POISON));
    mag_unaffects(30,mob,vict,NULL,SPELL_PANACEA,0,CAST_SPELL);
    assert(!affected_by_spell(vict,POISON_TYPE_SPIDER_NORMAL) && !AFF_FLAGGED(vict,AFF_POISON));
    medit_parse(d,clear); assert(!mob->monster_poison.type);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(800091,true), *target=fixture(800092,false);
    struct descriptor_data *d=target->desc;
    char open[]="t",offense[]="1",pounce[]="25",blows[]="26",charge[]="27";
    char enabled[]="enabled 1",bonus[]="bonus 5",die[]="die 1",quit[]="q",del[]="delete 27";
    char *contents=NULL; size_t length=0; FILE *out;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense); medit_parse(d,pounce); medit_parse(d,enabled); medit_parse(d,quit);
    medit_parse(d,blows); medit_parse(d,bonus); medit_parse(d,quit);
    medit_parse(d,charge); medit_parse(d,die); medit_parse(d,quit);
    assert(beast->monster_pounce && beast->monster_powerful_blows==5 && beast->monster_powerful_charge_die==1);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterPounce: 1\n") && strstr(contents,"MonsterPowerfulBlows: 5\n") && strstr(contents,"MonsterPowerfulCharge: 1\n")); free(contents);
    beast->monster_natural.bite=1; beast->monster_natural.claw=2; beast->monster_rake_count=2;
    GET_ATTACKS_THIS_ROUND(beast)=0; monster_charge_attacks(beast,target);
    assert(GET_ATTACKS_THIS_ROUND(beast)==3 && !beast->char_specials.monster_charge_pending);
    assert(beast->char_specials.monster_rake_ready==fixture_time+6);
    if (FIGHTING(beast)) stop_fighting(beast); if (FIGHTING(target)) stop_fighting(target);
    beast->monster_pounce=0; GET_ATTACKS_THIS_ROUND(beast)=0; monster_charge_attacks(beast,target);
    assert(GET_ATTACKS_THIS_ROUND(beast)==1 && !beast->char_specials.monster_charge_pending);
    if (FIGHTING(beast)) stop_fighting(beast); if (FIGHTING(target)) stop_fighting(target);
    medit_parse(d,del); assert(!beast->monster_powerful_charge_die);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(800093,true), *target=fixture(800094,false);
    struct char_data *saved_list=character_list, *saved_next=beast->next;
    char_from_room(beast); char_from_room(target); char_to_room(beast,1); char_to_room(target,1);
    beast->nr=0; beast->monster_pounce=1; beast->monster_natural.bite=1; beast->monster_natural.claw=2;
    SET_BIT_AR(MOB_FLAGS(beast),MOB_AGGRESSIVE); character_list=beast; beast->next=NULL;
    SET_BIT_AR(MOB_FLAGS(beast),MOB_NO_AI); mobile_activity();
    assert(!FIGHTING(beast) && GET_ATTACKS_THIS_ROUND(beast)==0);
    REMOVE_BIT_AR(MOB_FLAGS(beast),MOB_NO_AI);
    SET_BIT_AR(AFF_FLAGS(beast),AFF_STUN); mobile_activity();
    assert(!FIGHTING(beast) && GET_ATTACKS_THIS_ROUND(beast)==0);
    REMOVE_BIT_AR(AFF_FLAGS(beast),AFF_STUN);
    mobile_activity();
    assert(FIGHTING(beast)==target && GET_ATTACKS_THIS_ROUND(beast)==3);
    assert(!is_action_available(beast,atSTANDARD,FALSE) && !is_action_available(beast,atMOVE,FALSE));
    assert(!mob_try_monster_charge(beast,target));
    if (FIGHTING(beast)) stop_fighting(beast); if (FIGHTING(target)) stop_fighting(target);
    character_list=saved_list; beast->next=saved_next; beast->nr=NOBODY;
  }
  {
    struct char_data *beast=fixture(800095,true), *target=fixture(800096,false);
    struct descriptor_data *d=target->desc; char open[]="t",offense[]="1",pull[]="28",push[]="29",rake[]="30",rend[]="31";
    char chance[]="chance 100",feet[]="feet 10",attacks[]="attacks 2",rake_die[]="die 1",die[]="die 4",quit[]="q",clear[]="delete 28";
    char *contents=NULL; size_t length=0; FILE *out; int j;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense); medit_parse(d,pull); medit_parse(d,chance); medit_parse(d,feet); medit_parse(d,quit);
    medit_parse(d,push); medit_parse(d,chance); medit_parse(d,feet); medit_parse(d,quit);
    medit_parse(d,rake); medit_parse(d,attacks); medit_parse(d,rake_die); medit_parse(d,quit); medit_parse(d,rend); medit_parse(d,die); medit_parse(d,quit);
    assert(beast->monster_displace[0].chance==100 && beast->monster_displace[1].feet==10 && beast->monster_rake_count==2 && beast->monster_rake_die==1 && beast->monster_rend_die==4);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterPull: 100 10\n") && strstr(contents,"MonsterPush: 100 10\n") && strstr(contents,"MonsterRake: 2\n") && strstr(contents,"MonsterRakeDie: 1\n") && strstr(contents,"MonsterRend: 4\n")); free(contents);
    for (j=0;j<100 && combat_distance(beast,target)<10;j++) monster_displace_hit(beast,target,1);
    assert(combat_distance(beast,target)>=10);
    SET_BIT_AR(AFF_FLAGS(target),AFF_FREE_MOVEMENT);
    assert(!monster_displace_hit(beast,target,0)); REMOVE_BIT_AR(AFF_FLAGS(target),AFF_FREE_MOVEMENT);
    for (j=0;j<100 && combat_distance(beast,target)>0;j++) monster_displace_hit(beast,target,0);
    assert(combat_distance(beast,target)==0);
    beast->monster_displace[0].chance=beast->monster_displace[1].chance=0;
    FIGHTING(beast)=target;
    for (j=0;j<100 && !beast->char_specials.monster_rend_used;j++)
      perform_natural_attack(beast,0,0,ATTACK_TYPE_PRIMARY_EVO_CLAWS,2,FALSE);
    assert(beast->char_specials.monster_rend_used);
    beast->char_specials.monster_rend_until=fixture_time;
    for (j=0;j<100 && beast->char_specials.monster_rend_until==fixture_time;j++)
      perform_natural_attack(beast,0,0,ATTACK_TYPE_PRIMARY_EVO_CLAWS,2,FALSE);
    assert(beast->char_specials.monster_rend_until==fixture_time+6 && !beast->char_specials.monster_rend_used);
    {
      int before, delta=0;
      beast->monster_rend_die=0; beast->monster_rake_count=1;
      for (j=0;j<100 && !delta;j++) {
        beast->char_specials.monster_rake_ready=0; before=GET_HIT(target);
        monster_rake_attacks(beast,TRUE); delta=before-GET_HIT(target);
      }
      assert(delta==3); /* 1d1 plus half of the fixture's +4 Strength bonus. */
      beast->monster_rake_count=2; beast->monster_rend_die=4;
      beast->char_specials.monster_rake_ready=0;
    }
    monster_rake_attacks(beast,FALSE); assert(!beast->char_specials.monster_rake_ready);
    {
      struct char_data *grappler=fixture(800090,true), *opponent=fixture(800089,false);
      char argument[]="";
      grappler->monster_rake_count=2; FIGHTING(grappler)=opponent;
      assert(is_action_available(grappler,atSTANDARD,FALSE));
      do_grapple(grappler,argument,0,0);
      assert(!is_action_available(grappler,atSTANDARD,FALSE));
      if (GRAPPLE_TARGET(grappler)) { grapple_cleanup(grappler); grapple_cleanup(opponent); }
      FIGHTING(grappler)=NULL;
    }
    set_grapple(beast,target);
    {
      struct char_data *saved_list=character_list, *saved_next=beast->next;
      beast->nr=0; character_list=beast; beast->next=NULL;
      SET_BIT_AR(MOB_FLAGS(beast),MOB_NO_AI); mobile_activity();
      assert(!beast->char_specials.monster_rake_ready);
      REMOVE_BIT_AR(MOB_FLAGS(beast),MOB_NO_AI); mobile_activity();
      assert(beast->char_specials.monster_rake_ready==fixture_time+6);
      character_list=saved_list; beast->next=saved_next; beast->nr=NOBODY;
    }
    grapple_cleanup(beast); grapple_cleanup(target); FIGHTING(beast)=NULL;
    beast->monster_displace[0].chance=100; medit_parse(d,clear); assert(!beast->monster_displace[0].chance);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(800081,true), *target=fixture(800082,false);
    struct descriptor_data *d=target->desc; char open[]="t",offense[]="1",rock[]="32",trample[]="36",quit[]="q";
    char chance[]="chance 100",die[]="die 6",dc[]="dc 100",recharge[]="recharge 3";
    char *contents=NULL; size_t length=0; FILE *out;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense); medit_parse(d,rock); medit_parse(d,chance); medit_parse(d,die); medit_parse(d,recharge); medit_parse(d,quit);
    medit_parse(d,trample); medit_parse(d,chance); medit_parse(d,die); medit_parse(d,dc); medit_parse(d,recharge); medit_parse(d,quit);
    assert(beast->monster_special[0].chance==100 && beast->monster_special[1].dc==100);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterRock: 100 6 10 3\n") && strstr(contents,"MonsterTrample: 100 6 100 3\n")); free(contents);
    FIGHTING(beast)=target; beast->real_points.size=beast->points.size=SIZE_LARGE;
    assert(monster_rock_trample_round(beast,1)); assert(beast->char_specials.monster_special_ready[1]==fixture_time+18);
    assert(!monster_rock_trample_round(beast,1));
    FIGHTING(beast)=NULL;
    {
      struct char_data *thrower=fixture(800080,true), *victim=fixture(800079,false);
      thrower->monster_special[0].chance=100; thrower->monster_special[0].die=1;
      thrower->monster_special[0].dc=10; thrower->monster_special[0].recharge=3; FIGHTING(thrower)=victim;
      assert(monster_rock_trample_round(thrower,0));
      assert(thrower->char_specials.monster_special_ready[0]==fixture_time+18);
      assert(!is_action_available(thrower,atSTANDARD,FALSE));
      assert(!monster_rock_trample_round(thrower,0)); FIGHTING(thrower)=NULL;
    }
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(800071,true), *target=fixture(800072,false);
    struct descriptor_data *d=target->desc;
    char open[]="t", offense[]="1", quit[]="q", chance[]="chance 100", die[]="die 6", dc[]="dc 100", recharge[]="recharge 3";
    char choices[][4]={"33","34","37","39","40"};
    int indexes[]={2,3,4,5,6}, j; char *contents=NULL; size_t length=0; FILE *out;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense);
    for (j=0;j<5;j++) { medit_parse(d,choices[j]); medit_parse(d,chance); medit_parse(d,die); medit_parse(d,dc); medit_parse(d,recharge); medit_parse(d,quit); }
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterSmother: 100 6 100 3\n") && strstr(contents,"MonsterStrangle: 100 6 100 3\n") &&
           strstr(contents,"MonsterTrip: 100 6 100 3\n") && strstr(contents,"MonsterWeb: 100 6 100 3\n") &&
           strstr(contents,"MonsterWhirlwind: 100 6 100 3\n")); free(contents);
    FIGHTING(beast)=target; set_grapple(beast,target);
    assert(monster_remaining_round(beast,2)); assert(affected_by_spell(target,AFFECT_MONSTER_CHOKE));
    clear_grapple(target,beast); assert(!affected_by_spell(target,AFFECT_MONSTER_CHOKE));
    event_cancel_specific(beast,eSTANDARDACTION); set_grapple(beast,target);
    assert(monster_remaining_round(beast,3)); assert(affected_by_spell(target,AFFECT_MONSTER_CHOKE));
    clear_grapple(target,beast); event_cancel_specific(beast,eSTANDARDACTION);
    SET_BIT_AR(AFF_FLAGS(target),AFF_FREE_MOVEMENT);
    assert(!monster_remaining_round(beast,5)); REMOVE_BIT_AR(AFF_FLAGS(target),AFF_FREE_MOVEMENT);
    for (j=0;j<30 && !affected_by_spell(target,SPELL_WEB);j++) {
      event_cancel_specific(beast,eSTANDARDACTION); beast->char_specials.monster_special_ready[5]=0;
      monster_remaining_round(beast,5);
    }
    assert(affected_by_spell(target,SPELL_WEB) && AFF_FLAGGED(target,AFF_ENTANGLED));
    affect_from_char(target,SPELL_WEB); assert(!affected_by_spell(target,SPELL_WEB));
    event_cancel_specific(beast,eSTANDARDACTION);
    assert(monster_remaining_round(beast,6)); assert(affected_by_spell(beast,AFFECT_MONSTER_WHIRLWIND));
    assert(!monster_remaining_round(beast,6)); affect_from_char(beast,AFFECT_MONSTER_WHIRLWIND);
    FIGHTING(beast)=NULL;
    for (j=0;j<5;j++) { char command[32]; snprintf(command,sizeof(command),"delete %s",choices[j]); medit_parse(d,command); assert(!beast->monster_special[indexes[j]].chance); }
    free(d->olc); d->olc=NULL;
  }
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
  {
    struct char_data *beast=fixture(800005,true), *target=fixture(800006,false);
    struct char_data *bystander=fixture(800007,true), *spectator=fixture(800008,false);
    struct char_data *ally=fixture(800011,false), *pet=fixture(800012,true);
    struct group_data *party;
    int before, armor;
    struct descriptor_data *d=target->desc;
    char open[]="t", offense[]="1", rage[]="5", breath[]="6", burn[]="7";
    char enable[]="enabled 1", quit[]="q", type[]="type 1", chance[]="chance 100";
    char recharge[]="recharge 3", die[]="dice 6", dc[]="dc 100";
    char delete5[]="delete 5", delete6[]="delete 6", delete7[]="delete 7";
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense); medit_parse(d,rage); medit_parse(d,enable); medit_parse(d,quit);
    medit_parse(d,breath); medit_parse(d,type); medit_parse(d,chance); medit_parse(d,recharge); medit_parse(d,quit);
    medit_parse(d,burn); medit_parse(d,die); medit_parse(d,dc); medit_parse(d,quit);
    assert(beast->monster_blood_rage && beast->monster_breath.type==1 && beast->monster_breath.chance==100 &&
           beast->monster_breath.recharge==3 && beast->monster_burn.die==6 && beast->monster_burn.dc==100);
    {
      char *contents=NULL; size_t length=0; FILE *out=open_memstream(&contents,&length);
      assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
      assert(strstr(contents,"MonsterBloodRage: 1\n")); assert(strstr(contents,"MonsterBreath: 1 100 3\n"));
      assert(strstr(contents,"MonsterBurn: 6 100\n")); free(contents);
    }
    if (!group_list) group_list=create_list();
    {
      struct descriptor_data *ally_desc=ally->desc;
      target->desc=NULL; ally->desc=NULL;
      party=create_group(target); join_group(ally,party); join_group(pet,party);
      target->desc=d; ally->desc=ally_desc;
    }
    FIGHTING(beast)=target;
    {
      struct monster_area_context area;
      assert(monster_area_begin(beast,target,SPELL_FIRE_BREATHE,&area));
      assert(aoeOK(beast,target,SPELL_FIRE_BREATHE));
      assert(aoeOK(beast,ally,SPELL_FIRE_BREATHE));
      assert(aoeOK(beast,pet,SPELL_FIRE_BREATHE));
      assert(!aoeOK(beast,bystander,SPELL_FIRE_BREATHE));
      assert(!aoeOK(beast,spectator,SPELL_FIRE_BREATHE));
      FIGHTING(beast)=spectator;
      assert(aoeOK(beast,ally,SPELL_FIRE_BREATHE));
      assert(!aoeOK(beast,spectator,SPELL_FIRE_BREATHE));
      monster_area_end(beast,&area);
      assert(!beast->char_specials.monster_area_context);
      FIGHTING(beast)=target;
    }
    damage(target,beast,1,TYPE_UNDEFINED,DAM_BLUDGEON,FALSE);
    assert(beast->char_specials.monster_rage_pending);
    affect_total(beast); armor=GET_AC(beast);
    monster_blood_rage_round(beast);
    assert(GET_STR(beast)==20 && GET_CON(beast)==20 && GET_AC(beast)==armor-20);
    affect_from_char(beast,AFFECT_MONSTER_BLOOD_RAGE);
    assert(GET_STR(beast)==18 && GET_CON(beast)==18 && GET_AC(beast)==armor);
    {
      struct char_data *saved_list=character_list, *saved_next=beast->next;
      beast->nr=0; character_list=beast; beast->next=NULL;
      before=GET_HIT(target);
      SET_BIT_AR(MOB_FLAGS(beast),MOB_NO_AI); mobile_activity();
      assert(GET_HIT(target)==before && !beast->char_specials.monster_breath_ready);
      REMOVE_BIT_AR(MOB_FLAGS(beast),MOB_NO_AI);
      SET_BIT_AR(AFF_FLAGS(beast),AFF_STUN); mobile_activity();
      assert(GET_HIT(target)==before && !beast->char_specials.monster_breath_ready);
      REMOVE_BIT_AR(AFF_FLAGS(beast),AFF_STUN);
      mobile_activity();
      assert(GET_HIT(target)<before);
      character_list=saved_list; beast->next=saved_next; beast->nr=NOBODY;
    }
    assert(beast->char_specials.monster_breath_ready==fixture_time+18);
    assert(GET_HIT(ally)<10000 && GET_HIT(pet)<10000);
    assert(GET_HIT(bystander)==10000 && GET_HIT(spectator)==10000);
    {
      char menu[]="11", dc[]="dc 100", quit[]="q", fear[]="17", type[]="type 1";
      char chance[]="chance 100", duration[]="duration 3", recharge[]="recharge 2";
      char clear11[]="delete 11", clear17[]="delete 17";
      char *contents=NULL; size_t length=0; FILE *out;
      medit_parse(d,menu); medit_parse(d,dc); medit_parse(d,quit);
      assert(beast->monster_distraction_dc==100);
      for (tries=0; tries<100 && !affected_by_spell(target,AFFECT_MONSTER_DISTRACTION); tries++)
        damage(beast,target,1,TYPE_UNDEFINED,DAM_BLUDGEON,FALSE);
      assert(affected_by_spell(target,AFFECT_MONSTER_DISTRACTION));
      assert(!is_action_available(target,atSTANDARD,FALSE));
      affect_from_char(target,AFFECT_MONSTER_DISTRACTION);
      medit_parse(d,fear); medit_parse(d,type); medit_parse(d,chance);
      medit_parse(d,dc); medit_parse(d,duration); medit_parse(d,recharge); medit_parse(d,quit);
      out=open_memstream(&contents,&length); assert(out);
      assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
      assert(strstr(contents,"MonsterDistraction: 100\n"));
      assert(strstr(contents,"MonsterFear1: 1 100 100 3 2\n")); free(contents);
      for (tries=0; tries<100 && !affected_by_spell(target,SPELL_FEAR); tries++) {
        event_cancel_specific(beast,eSTANDARDACTION);
        beast->char_specials.monster_fear_ready[1]=0;
        assert(monster_fear_round(beast,1));
      }
      assert(affected_by_spell(target,SPELL_FEAR));
      assert(!affected_by_spell(bystander,SPELL_FEAR) && !affected_by_spell(spectator,SPELL_FEAR));
      affect_from_char(target,SPELL_FEAR); affect_from_char(ally,SPELL_FEAR); affect_from_char(pet,SPELL_FEAR);
      beast->monster_fear[1].type=2;
      for (tries=0; tries<100 && !affected_by_spell(target,SPELL_FEAR); tries++) {
        event_cancel_specific(beast,eSTANDARDACTION);
        beast->char_specials.monster_fear_ready[1]=0;
        assert(monster_fear_round(beast,1));
      }
      assert(affected_by_spell(target,SPELL_FEAR));
      assert(!affected_by_spell(ally,SPELL_FEAR) && !affected_by_spell(pet,SPELL_FEAR));
      affect_from_char(target,SPELL_FEAR);
      medit_parse(d,clear11); medit_parse(d,clear17);
      assert(!beast->monster_distraction_dc && !beast->monster_fear[1].type);
    }
    before=GET_HIT(target); event_cancel_specific(beast,eSTANDARDACTION);
    assert(!monster_breath_round(beast) && GET_HIT(target)==before);
    assert(beast->char_specials.monster_breath_ready==fixture_time+18);
    for (tries=2; tries<=5; tries++) {
      fixture_time+=18; beast->monster_breath.type=tries;
      event_cancel_specific(beast,eSTANDARDACTION);
      before=GET_HIT(target); monster_breath_round(beast);
      assert(GET_HIT(target)<before && GET_HIT(bystander)==10000 && GET_HIT(spectator)==10000);
    }
    before=GET_HIT(target); monster_burn_hit(beast,target);
    assert(GET_HIT(target)<before);
    for(tries=0;tries<50 && !affected_by_spell(target,AFFECT_MONSTER_BURN);tries++) monster_burn_hit(beast,target);
    assert(affected_by_spell(target,AFFECT_MONSTER_BURN));
    for(af=target->affected;af && af->spell!=AFFECT_MONSTER_BURN;af=af->next) {}
    assert(af && af->epic_save_dc==100);
    af->epic_save_dc=1;
    for(tries=0;tries<50 && affected_by_spell(target,AFFECT_MONSTER_BURN);tries++) {
      event_cancel_specific(target,eSTANDARDACTION); event_cancel_specific(target,eMOVEACTION);
      do_rollfire(target,"",0,0);
    }
    assert(!affected_by_spell(target,AFFECT_MONSTER_BURN));
    FIGHTING(beast)=NULL;
    medit_parse(d,delete5); medit_parse(d,delete6); medit_parse(d,delete7);
    assert(!beast->monster_blood_rage && !beast->monster_breath.type && !beast->monster_burn.die);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *attacker=fixture(800009,true), *victim=fixture(800010,false);
    attacker->monster_bleed.chance=100; attacker->monster_bleed.dice=1; attacker->monster_bleed.sides=1;
    damage(attacker,victim,1,TYPE_UNDEFINED,DAM_BLUDGEON,FALSE);
    assert(!affected_by_spell(victim,AFFECT_MONSTER_BLEED));
    damage(attacker,victim,0,SKILL_HEADBUTT,DAM_BLUDGEON,FALSE);
    assert(!affected_by_spell(victim,AFFECT_MONSTER_BLEED));
    damage(attacker,victim,10,SKILL_HEADBUTT,DAM_BLUDGEON,FALSE);
    assert(affected_by_spell(victim,AFFECT_MONSTER_BLEED));
    affect_from_char(victim,AFFECT_MONSTER_BLEED);
    for(tries=0; tries<100 && !affected_by_spell(victim,AFFECT_MONSTER_BLEED); tries++)
      hit(attacker,victim,TYPE_UNDEFINED,DAM_RESERVED_DBC,50,ATTACK_TYPE_PRIMARY);
    assert(affected_by_spell(victim,AFFECT_MONSTER_BLEED));
  }
  {
    struct char_data *crusher=fixture(800013,true), *victim=fixture(800014,false);
    struct descriptor_data *d=victim->desc;
    char open[]="t", offense[]="1", constrict[]="8", curse[]="9", quit[]="q";
    char dice[]="dice 1", chance[]="chance 100", dc[]="dc 100";
    char clear9[]="delete 8", clear10[]="delete 9";
    int before=GET_HIT(victim), hitroll=GET_HITROLL(victim), damroll=GET_DAMROLL(victim);
    int will_save=GET_SAVE(victim,SAVING_WILL);
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=crusher; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense); medit_parse(d,constrict);
    medit_parse(d,dice); medit_parse(d,quit); medit_parse(d,curse);
    medit_parse(d,chance); medit_parse(d,dc); medit_parse(d,quit);
    assert(crusher->monster_constrict_die==1 && crusher->monster_curse.chance==100 && crusher->monster_curse.dc==100);
    assert(monster_constrict(crusher,victim)>=0 && GET_HIT(victim)==before-1);
    for (tries=0; tries<50 && !affected_by_spell(victim,SPELL_CURSE); tries++) monster_curse_hit(crusher,victim);
    assert(affected_by_spell(victim,SPELL_CURSE) && AFF_FLAGGED(victim,AFF_CURSE));
    assert(GET_HITROLL(victim)==hitroll-2 && GET_DAMROLL(victim)==damroll-2 &&
           GET_SAVE(victim,SAVING_WILL)==will_save-2);
    call_magic(crusher,victim,NULL,SPELL_REMOVE_CURSE,0,30,CAST_SPELL);
    assert(!affected_by_spell(victim,SPELL_CURSE) && !AFF_FLAGGED(victim,AFF_CURSE));
    assert(GET_HITROLL(victim)==hitroll && GET_DAMROLL(victim)==damroll &&
           GET_SAVE(victim,SAVING_WILL)==will_save);
    for (tries=0; tries<50 && !affected_by_spell(victim,SPELL_CURSE); tries++)
      damage(crusher,victim,10,SKILL_HEADBUTT,DAM_BLUDGEON,FALSE);
    assert(affected_by_spell(victim,SPELL_CURSE));
    affect_from_char(victim,SPELL_CURSE);
    {
      char *contents=NULL; size_t length=0; FILE *out=open_memstream(&contents,&length);
      assert(out); assert(write_mobile_espec(1,crusher,out)>=0); fclose(out);
      assert(strstr(contents,"MonsterConstrict: 1\n"));
      assert(strstr(contents,"MonsterCurse: 100 100\n")); free(contents);
    }
    medit_parse(d,clear9); medit_parse(d,clear10);
    assert(!crusher->monster_constrict_die && !crusher->monster_curse.chance);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *carrier=fixture(800015,true), *victim=fixture(800016,false);
    struct descriptor_data *d=victim->desc;
    struct affected_type *infection, *hurt;
    int before=GET_DEX(victim);
    char open[]="t", offense[]="1", disease[]="10", quit[]="q";
    char type[]="type 3", chance[]="chance 100", dc[]="dc 100", clear[]="delete 10";
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=carrier; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,offense); medit_parse(d,disease);
    medit_parse(d,type); assert(carrier->monster_disease.dc==12);
    medit_parse(d,chance); medit_parse(d,dc); medit_parse(d,quit);
    assert(carrier->monster_disease.type==3 && carrier->monster_disease.chance==100);
    for (tries=0; tries<50 && !affected_by_spell(victim,AFFECT_DISEASE_INFECTION); tries++)
      damage(carrier,victim,10,SKILL_HEADBUTT,DAM_BLUDGEON,FALSE);
    assert(affected_by_spell(victim,AFFECT_DISEASE_INFECTION));
    for (infection=victim->affected; infection && infection->spell!=AFFECT_DISEASE_INFECTION; infection=infection->next) {}
    assert(infection && infection->duration>0 && infection->specific==3 && infection->epic_save_dc==100);
    assert(!affected_by_spell(victim,AFFECT_DISEASE_DAMAGE));
    for (tries=0; tries<50 && !affected_by_spell(victim,AFFECT_DISEASE_DAMAGE); tries++) {
      infection->duration=0; affect_update();
    }
    assert(affected_by_spell(victim,AFFECT_DISEASE_DAMAGE) && GET_DEX(victim)<before);
    for (hurt=victim->affected; hurt && hurt->spell!=AFFECT_DISEASE_DAMAGE; hurt=hurt->next) {}
    assert(hurt); hurt->duration=0; affect_update();
    assert(hurt->duration==0); /* Damage cannot heal naturally while infected. */
    call_magic(carrier,victim,NULL,SPELL_REMOVE_DISEASE,0,1,CAST_SPELL);
    assert(affected_by_spell(victim,AFFECT_DISEASE_INFECTION));
    infection->epic_save_dc=1;
    call_magic(carrier,victim,NULL,SPELL_REMOVE_DISEASE,0,30,CAST_SPELL);
    assert(!affected_by_spell(victim,AFFECT_DISEASE_INFECTION));
    assert(affected_by_spell(victim,AFFECT_DISEASE_DAMAGE));
    affect_update(); /* Healing resumes after the infection is cured. */
    {
      char *contents=NULL; size_t length=0; FILE *out=open_memstream(&contents,&length);
      assert(out); assert(write_mobile_espec(1,carrier,out)>=0); fclose(out);
      assert(strstr(contents,"MonsterDisease: 3 100 100\n")); free(contents);
    }
    for (tries=0; tries<50 && !affected_by_spell(victim,AFFECT_DISEASE_INFECTION); tries++)
      disease_expose(carrier,victim,2,100);
    assert(affected_by_spell(victim,AFFECT_DISEASE_INFECTION));
    for (infection=victim->affected; infection && infection->spell!=AFFECT_DISEASE_INFECTION; infection=infection->next) {}
    infection->epic_save_dc=1;
    for (tries=0; tries<100 && affected_by_spell(victim,AFFECT_DISEASE_INFECTION); tries++) {
      for (infection=victim->affected; infection && infection->spell!=AFFECT_DISEASE_INFECTION; infection=infection->next) {}
      assert(infection); infection->duration=0; affect_update();
    }
    assert(!affected_by_spell(victim,AFFECT_DISEASE_INFECTION));
    medit_parse(d,clear); assert(!carrier->monster_disease.type);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *source=fixture(800017,true), *victim=fixture(800018,false);
    struct affected_type *infection;
    int type;
    for (type=DISEASE_BUBONIC_PLAGUE; type<=DISEASE_DEMENTIA_DUST; type++) {
      for (tries=0; tries<100 && !affected_by_spell(victim,AFFECT_DISEASE_INFECTION); tries++)
        disease_expose(source,victim,type,100);
      assert(affected_by_spell(victim,AFFECT_DISEASE_INFECTION));
      for (infection=victim->affected; infection && infection->spell!=AFFECT_DISEASE_INFECTION; infection=infection->next) {}
      assert(infection && infection->specific==type);
      if (type==DISEASE_MUMMY_ROT) assert(infection->duration==10);
      if (type==DISEASE_LEPROSY) assert(infection->duration>=14*SECS_PER_MUD_DAY/6);
      for (tries=0;tries<50;tries++) {
        infection->duration=0; affect_update();
        if ((type==DISEASE_DEMENTIA_DUST && dementia_dust_stage(victim)>0) ||
            (type!=DISEASE_DEMENTIA_DUST && affected_by_spell(victim,AFFECT_DISEASE_DAMAGE))) break;
      }
      assert(tries<50);
      if (type==DISEASE_BUBONIC_PLAGUE) assert(affected_by_spell(victim,AFFECT_DISEASE_FATIGUE));
      if (type==DISEASE_DEMENTIA_DUST) {
        struct affected_type *symptom;
        assert(dementia_dust_stage(victim)==1 && AFF_FLAGGED(victim,AFF_SHAKEN));
        LAUGHING_TOUCH_USES(victim)=LAUGHING_TOUCH_USES_PER_DAY(victim);
        GRAVE_TOUCH_USES(victim)=GRAVE_TOUCH_USES_PER_DAY(victim);
        for (tries=0; tries<100 && dementia_dust_stage(victim)<2; tries++) {
          infection->duration=0; affect_update();
        }
        assert(dementia_dust_stage(victim)==2);
        assert(LAUGHING_TOUCH_USES_PER_DAY(victim)==3 && GRAVE_TOUCH_USES_PER_DAY(victim)==3);
        assert(LAUGHING_TOUCH_USES(victim)<=3 && GRAVE_TOUCH_USES(victim)<=3);
        for (tries=0; tries<100 && dementia_dust_stage(victim)<3; tries++) {
          infection->duration=0; affect_update();
        }
        for (symptom=victim->affected; symptom && symptom->spell!=AFFECT_DEMENTIA_SYMPTOMS; symptom=symptom->next) {}
        assert(symptom && dementia_dust_stage(victim)==3);
        symptom->epic_baseline=fixture_time/6; symptom->epic_flags=1;
        assert(dementia_dust_action_lost(victim) && dementia_dust_action_lost(victim));
        symptom->epic_flags=0;
        assert(!dementia_dust_action_lost(victim));
        for (tries=0; tries<100 && dementia_dust_stage(victim)<4; tries++) {
          infection->duration=0; affect_update();
        }
        assert(dementia_dust_stage(victim)==4);
        FIGHTING(victim)=source;
        for (tries=0; tries<100 && infection->epic_flags!=1; tries++) {
          infection->duration=0; affect_update();
        }
        assert(infection->epic_flags==1 && dementia_dust_stage(victim)==4);
        affect_update();
        assert(dementia_dust_stage(victim)==4 && FIGHTING(victim)==source);
        FIGHTING(victim)=NULL;
        affect_update();
        assert(dementia_dust_stage(victim)==5);
        for (symptom=victim->affected; symptom && symptom->spell!=AFFECT_DEMENTIA_SYMPTOMS; symptom=symptom->next) {}
        assert(symptom);
        /* If the first save succeeded, retry hourly cycles until one fails. */
        for (tries=0; tries<100 && !dementia_dust_comatose(victim); tries++) {
          fixture_time+=3*SECS_PER_MUD_HOUR; dementia_dust_sleep_update();
        }
        assert(dementia_dust_comatose(victim) && AFF_FLAGGED(victim,AFF_SLEEP) && GET_POS(victim)==POS_SLEEPING);
        change_position(victim,POS_STANDING);
        assert(GET_POS(victim)==POS_SLEEPING);
        fixture_time+=29; affect_update();
        assert(dementia_dust_comatose(victim));
        fixture_time++; affect_update();
        assert(!dementia_dust_comatose(victim) && !AFF_FLAGGED(victim,AFF_SLEEP) && GET_POS(victim)==POS_RECLINING);
        symptom->epic_source=fixture_time+3*SECS_PER_MUD_HOUR; symptom->epic_save_dc=100;
        fixture_time+=3*SECS_PER_MUD_HOUR-1; dementia_dust_sleep_update();
        assert(!dementia_dust_comatose(victim));
        FIGHTING(victim)=source;
        fixture_time++; dementia_dust_sleep_update();
        assert(!dementia_dust_comatose(victim));
        FIGHTING(victim)=NULL;
        for (tries=0; tries<100 && !dementia_dust_comatose(victim); tries++) {
          fixture_time+=3*SECS_PER_MUD_HOUR; dementia_dust_sleep_update();
        }
        assert(dementia_dust_comatose(victim));
        infection->epic_save_dc=1;
        call_magic(source,victim,NULL,SPELL_REMOVE_DISEASE,0,30,CAST_SPELL);
        assert(!affected_by_spell(victim,AFFECT_DISEASE_INFECTION));
        assert(dementia_dust_stage(victim)==5);
        call_magic(source,victim,NULL,SPELL_RESTORATION,0,30,CAST_SPELL);
        assert(dementia_dust_stage(victim)==0);
      } else if (type==DISEASE_MUMMY_ROT) {
        infection->epic_save_dc=1;
        call_magic(source,victim,NULL,SPELL_REMOVE_DISEASE,0,30,CAST_SPELL);
        assert(disease_has_mummy_rot(victim));
        call_magic(source,victim,NULL,SPELL_REMOVE_CURSE,0,30,CAST_SPELL);
        assert(infection->epic_baseline==fixture_time+60);
        fixture_time+=61;
        call_magic(source,victim,NULL,SPELL_REMOVE_DISEASE,0,30,CAST_SPELL);
        assert(disease_has_mummy_rot(victim));
        call_magic(source,victim,NULL,SPELL_REMOVE_CURSE,0,30,CAST_SPELL);
        call_magic(source,victim,NULL,SPELL_REMOVE_DISEASE,0,30,CAST_SPELL);
        assert(!disease_has_mummy_rot(victim));
      } else affect_from_char(victim,AFFECT_DISEASE_INFECTION);
      affect_from_char(victim,AFFECT_DISEASE_DAMAGE);
      affect_from_char(victim,AFFECT_DISEASE_FATIGUE);
      affect_from_char(victim,AFFECT_MONSTER_ABILITY_DRAIN);
    }
  }
  {
    struct char_data *attacker=fixture(800019,true), *victim=fixture(800020,false);
    struct affected_type *level;
    struct descriptor_data *d=victim->desc;
    char open[]="t", category[]="1", energy[]="12", levels[]="levels 2", dc[]="dc 100", quit[]="q", clear[]="delete 12";
    char *contents=NULL; size_t length=0; FILE *out;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=attacker; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,category); medit_parse(d,energy);
    medit_parse(d,levels); medit_parse(d,dc); medit_parse(d,quit);
    out=open_memstream(&contents,&length); assert(out);
    assert(write_mobile_espec(1,attacker,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterEnergyDrain: 2 100\n")); free(contents);
    attacker->monster_energy_drain.levels=2; attacker->monster_energy_drain.dc=100;
    SET_BIT_AR(AFF_FLAGS(victim),AFF_DEATH_WARD);
    assert(!monster_energy_drain_hit(attacker,victim,FALSE));
    assert(!affected_by_spell(victim,AFFECT_MONSTER_ENERGY_DRAIN));
    REMOVE_BIT_AR(AFF_FLAGS(victim),AFF_DEATH_WARD);
    assert(!monster_energy_drain_hit(attacker,victim,TRUE));
    assert(get_char_affect_modifier(victim,AFFECT_LEVEL_DRAIN,APPLY_SPECIAL)==4);
    assert(attacker->char_specials.monster_drain_temp_hp==20);
    for (level=victim->affected; level; level=level->next)
      if (level->spell==AFFECT_MONSTER_ENERGY_DRAIN) level->epic_cast_serial=fixture_time-1;
    affect_update();
    assert(affected_by_spell(victim,AFFECT_MONSTER_ENERGY_DRAIN));
    call_magic(attacker,victim,NULL,SPELL_RESTORATION,0,30,CAST_SPELL);
    assert(!affected_by_spell(victim,AFFECT_MONSTER_ENERGY_DRAIN));
    assert(!get_char_affect_modifier(victim,AFFECT_LEVEL_DRAIN,APPLY_SPECIAL));
    medit_parse(d,clear); assert(!attacker->monster_energy_drain.levels);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(800021,true), *target=fixture(800022,false);
    struct affected_type *binding;
    beast->monster_restriction[1].chance=100; beast->monster_restriction[1].dc=100;
    beast->monster_restriction[1].duration=1; beast->monster_restriction[1].die=1;
    for (tries=0; tries<100 && !affected_by_spell(target,AFFECT_MONSTER_ENTRAP); tries++)
      monster_entrap_hit(beast,target);
    assert(affected_by_spell(target,AFFECT_MONSTER_ENTRAP) && AFF_FLAGGED(target,AFF_ENTANGLED));
    for (binding=target->affected; binding && binding->spell!=AFFECT_MONSTER_ENTRAP; binding=binding->next) {}
    assert(binding && binding->epic_cl==10);
    binding->epic_save_type=100; event_cancel_specific(target,eSTANDARDACTION);
    do_attackbinding(target,"self",0,0); assert(binding->epic_cl==10);
    binding->epic_save_type=0; binding->epic_cl=1;
    for (tries=0; tries<100 && affected_by_spell(target,AFFECT_MONSTER_ENTRAP); tries++) {
      event_cancel_specific(target,eSTANDARDACTION); do_attackbinding(target,"self",0,0);
    }
    assert(!affected_by_spell(target,AFFECT_MONSTER_ENTRAP));
    for (tries=0; tries<100 && !affected_by_spell(target,AFFECT_MONSTER_ENTRAP); tries++)
      monster_entrap_hit(beast,target);
    for (tries=0; tries<100 && get_char_affect_modifier(target,AFFECT_MONSTER_ENTRAP,APPLY_NONE)<2; tries++)
      monster_entrap_hit(beast,target);
    assert(get_char_affect_modifier(target,AFFECT_MONSTER_ENTRAP,APPLY_NONE)==2);
    affect_from_char(target,AFFECT_MONSTER_ENTRAP);
    beast->monster_restriction[3].chance=100; beast->monster_restriction[3].die=1;
    beast->monster_restriction[3].dc=10; beast->monster_restriction[3].duration=1;
    beast->points.size=beast->real_points.size=SIZE_LARGE;
    set_grapple(beast,target);
    for (tries=0; tries<100 && !affected_by_spell(target,AFFECT_MONSTER_CONTAINED); tries++) {
      event_cancel_specific(beast,eSTANDARDACTION);
      monster_swallow_attempt(beast,FALSE);
    }
    assert(affected_by_spell(target,AFFECT_MONSTER_CONTAINED));
    assert(!GRAPPLE_TARGET(beast) && !GRAPPLE_ATTACKER(target));
    for (binding=target->affected; binding && binding->spell!=AFFECT_MONSTER_CONTAINED; binding=binding->next) {}
    assert(binding && binding->epic_source==GET_ID(beast));
    char_from_room(beast);
    assert(affected_by_spell(target,AFFECT_MONSTER_CONTAINED));
    char_to_room(beast,1);
    assert(IN_ROOM(target)==1 && affected_by_spell(target,AFFECT_MONSTER_CONTAINED));
    char_from_room(beast); char_to_room(beast,0);
    assert(IN_ROOM(target)==0 && affected_by_spell(target,AFFECT_MONSTER_CONTAINED));
    affect_from_char(target,AFFECT_MONSTER_CONTAINED);
    beast->monster_restriction[2].chance=100;
    set_grapple(beast,target);
    for (tries=0; tries<100 && !affected_by_spell(target,AFFECT_MONSTER_CONTAINED); tries++)
      monster_swallow_attempt(beast,TRUE);
    assert(affected_by_spell(target,AFFECT_MONSTER_CONTAINED));
    affect_from_char(target,AFFECT_MONSTER_CONTAINED);
    beast->monster_restriction[0].chance=100; beast->monster_restriction[0].dc=100;
    beast->monster_restriction[0].die=1; beast->monster_restriction[0].duration=1;
    FIGHTING(beast)=target;
    for (tries=0; tries<100 && !affected_by_spell(target,AFFECT_MONSTER_CONTAINED); tries++) {
      event_cancel_specific(beast,eSTANDARDACTION); event_cancel_specific(beast,eMOVEACTION);
      monster_engulf_round(beast);
    }
    assert(affected_by_spell(target,AFFECT_MONSTER_CONTAINED) && AFF_FLAGGED(target,AFF_PINNED));
    char_from_room(beast);
    assert(!affected_by_spell(target,AFFECT_MONSTER_CONTAINED));
    char_to_room(beast,0); FIGHTING(beast)=NULL;
    assert(monster_entrap_verbal_spell(SPELL_TELEPORT));
    assert(monster_entrap_verbal_spell(SPELL_BLUR));
    assert(!monster_entrap_verbal_spell(SPELL_FIREBALL));
    do_engulfchoice(target,"attack",0,0);
    beast->monster_restriction[0].dc=1; FIGHTING(beast)=target;
    event_cancel_specific(beast,eSTANDARDACTION); event_cancel_specific(beast,eMOVEACTION);
    GET_TOTAL_AOO(target)=0; REMOVE_BIT_AR(AFF_FLAGS(target),AFF_FLAT_FOOTED);
    assert(monster_engulf_round(beast));
    assert(GET_TOTAL_AOO(target)==1 && affected_by_spell(target,AFFECT_MONSTER_CONTAINED));
    affect_from_char(target,AFFECT_MONSTER_CONTAINED);
    do_engulfchoice(target,"dodge",0,0); FIGHTING(beast)=NULL;
    {
      struct descriptor_data *d=target->desc;
      char open[]="t", category[]="1", engulf[]="13", entrap[]="14", fast[]="15", swallow[]="35";
      char chance[]="chance 55", dc[]="dc 18", die[]="die 6", duration[]="duration 2", quit[]="q";
      char hp[]="hp 125", hardness[]="hardness 7";
      char delete13[]="delete 13", delete14[]="delete 14", delete15[]="delete 15", delete35[]="delete 35";
      char *contents=NULL; size_t length=0; FILE *out;
      d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
      medit_parse(d,open); medit_parse(d,category);
      medit_parse(d,engulf); medit_parse(d,chance); medit_parse(d,dc); medit_parse(d,die); medit_parse(d,quit);
      medit_parse(d,entrap); medit_parse(d,chance); medit_parse(d,dc); medit_parse(d,duration);
      medit_parse(d,hp); medit_parse(d,hardness); medit_parse(d,quit);
      medit_parse(d,fast); medit_parse(d,chance); medit_parse(d,quit);
      medit_parse(d,swallow); medit_parse(d,chance); medit_parse(d,die); medit_parse(d,quit);
      out=open_memstream(&contents,&length); assert(out);
      assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
      assert(strstr(contents,"MonsterRestriction0: 55 18 6 1\n"));
      assert(strstr(contents,"MonsterRestriction1: 55 18 1 2\n"));
      assert(strstr(contents,"MonsterEntrapMaterial: 125 7\n"));
      assert(strstr(contents,"MonsterRestriction2: 55 10 1 1\n"));
      assert(strstr(contents,"MonsterRestriction3: 55 10 6 1\n")); free(contents);
      medit_parse(d,delete13); medit_parse(d,delete14); medit_parse(d,delete15); medit_parse(d,delete35);
      assert(!beast->monster_restriction[0].chance && !beast->monster_restriction[1].chance &&
             !beast->monster_restriction[2].chance && !beast->monster_restriction[3].chance &&
             !beast->monster_entrap_hp && !beast->monster_entrap_hardness);
      free(d->olc); d->olc=NULL;
    }
  }
  {
    struct char_data *beast=fixture(800061,true), *attacker=fixture(800062,false);
    struct descriptor_data *d=attacker->desc; struct obj_data *item;
    char open[]="t", defense[]="2", quit[]="q", *contents=NULL;
    char choices[][4]={"1","2","3","4","5"};
    char *commands[]={"enabled 1","room 900001","bonus 12","amount 7","amount 4"};
    char bypass[]="bypass 2"; size_t length=0; FILE *out; int j, hp;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,defense);
    for (j=0;j<5;j++) { char command[32]; snprintf(command,sizeof(command),"%s",commands[j]);
      medit_parse(d,choices[j]); medit_parse(d,command); if (j==3) medit_parse(d,bypass); medit_parse(d,quit); }
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterAmorphous: 1\n") && strstr(contents,"MonsterResurrectionRoom: 900001\n") &&
           strstr(contents,"MonsterChannelResistance: 12\n") && strstr(contents,"MonsterDamageReduction: 7\nMonsterDRBypass: 2\n") &&
           strstr(contents,"MonsterFastHealing: 4\n")); free(contents);
    assert(is_immune_to_crits(attacker,beast)); assert(!can_sneak_attack(attacker,beast));
    assert(apply_damage_reduction(attacker,beast,NULL,20,FALSE,ATTACK_TYPE_UNARMED)==13);
    assert(apply_damage_reduction_typed(attacker,beast,20,ATTACK_TYPE_UNARMED,DAM_FIRE)==20);
    assert(apply_damage_reduction_typed_context(attacker,beast,20,ATTACK_TYPE_UNARMED,DAM_BLUDGEON,FALSE)==20);
    GET_HIT(beast)-=20; hp=GET_HIT(beast); affect_update(); assert(GET_HIT(beast)==hp+4);
    beast->monster_fast_healing=0;
    for (j=0;j<5;j++) { char command[32]; snprintf(command,sizeof(command),"delete %s",choices[j]); medit_parse(d,command); }
    assert(!beast->monster_amorphous && !beast->monster_resurrection_room && !beast->monster_channel_resistance &&
           !beast->monster_dr_amount && !beast->monster_fast_healing);
    free(d->olc); d->olc=NULL;
    /* The destination and cooldown file survive the normal death pipeline. */
    mkdir("etc",0700); beast->nr=0; beast->monster_resurrection_room=900001;
    item=create_obj(); item->name=strdup("resurrection-token"); item->short_description=strdup("a token");
    item->description=strdup("A token lies here."); obj_to_char(item,beast);
    raw_kill(beast,attacker);
    assert(find_char(GET_ID(beast))==beast && IN_ROOM(beast)==1 && GET_HIT(beast)==GET_MAX_HIT(beast));
    assert(IN_ROOM(item)==0 && !beast->carrying);
    out=fopen("etc/monster_resurrection_1","r"); assert(out); fclose(out);
    assert(monster_resurrection_cooldown(1)==fixture_time+SECS_PER_MUD_YEAR);
  }
  {
    struct char_data *beast=fixture(800051,true), *attacker=fixture(800052,false);
    struct descriptor_data *d=attacker->desc; char open[]="t", category[]="2",quit[]="q";
    char choices[][4]={"6","7","8","9","10"};
    char enabled[]="enabled 1", chance[]="chance 100", fire[]="toggle 1", poison[]="toggle 6", paralysis[]="toggle 8";
    char *contents=NULL; size_t length=0; FILE *out;
    int hp;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,category);
    medit_parse(d,choices[0]); medit_parse(d,enabled); medit_parse(d,quit);
    medit_parse(d,choices[1]); medit_parse(d,chance); medit_parse(d,quit);
    medit_parse(d,choices[2]); medit_parse(d,fire); medit_parse(d,poison); medit_parse(d,paralysis); medit_parse(d,quit);
    medit_parse(d,choices[3]); medit_parse(d,enabled); medit_parse(d,quit);
    medit_parse(d,choices[4]); medit_parse(d,enabled); medit_parse(d,quit);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterFerocity: 1\n") && strstr(contents,"MonsterFortification: 100\n") &&
           strstr(contents,"MonsterImmunities: 161\n") && strstr(contents,"MonsterIncorporeal: 1\n") &&
           strstr(contents,"MonsterLightBlindness: 1\n")); free(contents);
    assert(is_immune_to_crits(attacker,beast) && !can_poison(beast) && paralysis_immunity(beast));
    assert(IS_INCORPOREAL(beast));
    assert(damage_handling(attacker,beast,20,TYPE_HIT,DAM_FIRE,ATTACK_TYPE_UNARMED)==0);
    assert(damage_handling(attacker,beast,20,TYPE_HIT,DAM_BLUDGEON,ATTACK_TYPE_UNARMED)==0);
    beast->monster_incorporeal=0;
    GET_HIT(beast)=-1; update_pos(beast);
    assert(GET_POS(beast)>=POS_FIGHTING && AFF_FLAGGED(beast,AFF_STAGGERED));
    hp=GET_HIT(beast); update_damage_and_effects_over_time(); assert(GET_HIT(beast)==hp-1);
    GET_HIT(beast)=1; update_pos(beast); assert(!affected_by_spell(beast,AFFECT_MONSTER_FEROCITY));
    SET_BIT(ROOM_AFFECTIONS(0),RAFF_LIGHT); affect_update(); assert(AFF_FLAGGED(beast,AFF_BLIND));
    affect_update(); assert(!affected_by_spell(beast,AFFECT_MONSTER_LIGHT_BLIND));
    affect_update(); assert(!affected_by_spell(beast,AFFECT_MONSTER_LIGHT_BLIND));
    REMOVE_BIT(ROOM_AFFECTIONS(0),RAFF_LIGHT); affect_update();
    SET_BIT(ROOM_AFFECTIONS(0),RAFF_LIGHT); affect_update(); assert(AFF_FLAGGED(beast,AFF_BLIND));
    REMOVE_BIT(ROOM_AFFECTIONS(0),RAFF_LIGHT); affect_from_char(beast,AFFECT_MONSTER_LIGHT_BLIND);
    GET_HIT(beast)=-GET_CON(beast); update_pos(beast); assert(GET_POS(beast)==POS_DEAD); GET_HIT(beast)=1; GET_POS(beast)=POS_STANDING;
    { int j; for (j=0;j<5;j++) { char command[32]; snprintf(command,sizeof(command),"delete %s",choices[j]); medit_parse(d,command); } }
    assert(!beast->monster_ferocity && !beast->monster_fortification && !beast->monster_immunities && !beast->monster_incorporeal && !beast->monster_light_blindness);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(800041,true), *attacker=fixture(800042,false);
    struct descriptor_data *d=attacker->desc; char open[]="t", category[]="2",quit[]="q";
    char choices[][4]={"11","12","13","14","15","16"};
    char enabled[]="enabled 1", type[]="type 1", chance[]="chance 100", save[]="save 0", dc[]="dc 30", amount[]="amount 5", bypass[]="bypass 3";
    char *contents=NULL; size_t length=0; FILE *out; int j;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,category);
    for (j=0;j<6;j++) {
      medit_parse(d,choices[j]);
      if (j==3) { medit_parse(d,type); medit_parse(d,chance); medit_parse(d,save); medit_parse(d,dc); }
      else if (j==5) { medit_parse(d,amount); medit_parse(d,bypass); }
      else medit_parse(d,enabled);
      medit_parse(d,quit);
    }
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterLightSensitivity: 1\n") && strstr(contents,"MonsterNaturalInvisibility: 1\n") &&
           strstr(contents,"MonsterNegativeAffinity: 1\n") && strstr(contents,"MonsterPsychicResilience: 1\n") &&
           strstr(contents,"MonsterBloodPoisonType: 1\nMonsterBloodPoisonChance: 100\n") &&
           strstr(contents,"MonsterRegeneration: 5\nMonsterRegenBypass: 3\n")); free(contents);
    assert(!INVIS_OK(attacker,beast)); SET_BIT_AR(AFF_FLAGS(attacker),AFF_DETECT_INVIS); assert(INVIS_OK(attacker,beast));
    REMOVE_BIT_AR(AFF_FLAGS(attacker),AFF_DETECT_INVIS);
    GET_HIT(beast)=-100; update_pos(beast); assert(GET_POS(beast)==POS_INCAP && GET_HIT(beast)>-GET_CON(beast));
    j=GET_HIT(beast); affect_update(); assert(GET_HIT(beast)==j+5);
    beast->char_specials.monster_regen_suppressed_until=fixture_time+12;
    j=GET_HIT(beast); affect_update(); assert(GET_HIT(beast)==j);
    GET_HIT(beast)=100; GET_POS(beast)=POS_STANDING; beast->char_specials.monster_regen_suppressed_until=0;
    assert(damage_handling(attacker,beast,20,TYPE_HIT,DAM_NEGATIVE,ATTACK_TYPE_UNARMED)==0);
    assert(GET_HIT(beast)==120);
    beast->monster_natural_invisibility=0;
    for (j=0;j<30 && GET_HIT(beast)==120;j++)
      mag_damage(10,attacker,beast,NULL,MOB_ABILITY_CORRUPTION,0,SAVING_FORT,CAST_INNATE);
    assert(GET_HIT(beast)>120);
    j=GET_HIT(beast);
    mag_points(10,attacker,beast,NULL,SPELL_CURE_LIGHT,SAVING_WILL,CAST_INNATE);
    assert(GET_HIT(beast)<j);
    damage(attacker,beast,50,TYPE_UNDEFINED,DAM_FIRE,FALSE);
    assert(beast->char_specials.monster_regen_suppressed_until==fixture_time+12);
    for (j=0;j<6;j++) { char command[32]; snprintf(command,sizeof(command),"delete %s",choices[j]); medit_parse(d,command); }
    assert(!beast->monster_light_sensitivity && !beast->monster_natural_invisibility && !beast->monster_negative_affinity &&
           !beast->monster_poisonous_blood.type && !beast->monster_psychic_resilience && !beast->monster_regeneration);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(800031,true), *attacker=fixture(800032,false);
    struct descriptor_data *d=attacker->desc; char open[]="t", category[]="2",quit[]="q";
    char choices[][4]={"17","18","19","20","21","22","23"};
    char fire[]="fire 20",cold[]="cold 50",enabled[]="enabled 1",sr[]="amount 27",types[]="types 3",minhp[]="hp 10";
    char *contents=NULL; size_t length=0; FILE *out; int j;
    time_t saved_time=fixture_time;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,category);
    for (j=0;j<7;j++) {
      medit_parse(d,choices[j]);
      if (j==0) medit_parse(d,fire);
      else if (j==2) medit_parse(d,sr);
      else if (j==3) { medit_parse(d,types); medit_parse(d,minhp); }
      else if (j==5) medit_parse(d,cold);
      else medit_parse(d,enabled);
      medit_parse(d,quit);
    }
    assert(GET_RESISTANCES(beast,DAM_FIRE)==20 && GET_RESISTANCES(beast,DAM_COLD)==-50);
    assert(compute_spell_res(attacker,beast,0)>=27);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterRockCatching: 1\n") && strstr(contents,"MonsterSpellResistance: 27\n") &&
           strstr(contents,"MonsterSplitTypes: 3\nMonsterSplitMinHP: 10\n") &&
           strstr(contents,"MonsterSunlightPowerless: 1\n") && strstr(contents,"MonsterWaterDependency: 1\n") &&
           strstr(contents,"ResFire: 20\n") && strstr(contents,"ResCold: -50\n")); free(contents);
    beast->monster_sunlight_powerless=0; affect_update(); assert(beast->char_specials.monster_dry_since==fixture_time);
    fixture_time+=60*GET_CON(beast); affect_update(); assert(beast->char_specials.monster_water_stage==1 && GET_POS(beast)==POS_INCAP);
    world[0].sector_type=SECT_WATER_SWIM; affect_update(); assert(!beast->char_specials.monster_water_stage && !beast->char_specials.monster_dry_since);
    world[0].sector_type=SECT_INSIDE; fixture_time=saved_time; GET_HIT(beast)=100; GET_POS(beast)=POS_STANDING;
    {
      struct char_data *copy;
      mob_proto=calloc(1,sizeof(*mob_proto)); assert(mob_proto); *mob_proto=*beast;
      mob_proto[0].nr=0; IN_ROOM(&mob_proto[0])=NOWHERE; mob_proto[0].affected=NULL;
      GET_HIT(&mob_proto[0])=100; GET_PSP(&mob_proto[0])=100; GET_MAX_HIT(&mob_proto[0])=100;
      beast->nr=0; beast->monster_sunlight_powerless=0;
      damage(attacker,beast,10,TYPE_UNDEFINED,DAM_SLICE,FALSE);
      for (copy=character_list;copy && !copy->monster_split_spawn;copy=copy->next) {}
      assert(copy && IN_ROOM(copy)==IN_ROOM(beast) && GET_EXP(copy)==0 && GET_GOLD(copy)==0);
      assert(GET_HIT(copy)==GET_HIT(beast));
      beast->nr=NOBODY;
    }
    beast->monster_sunlight_powerless=1;
    {
      struct char_data *thrower=fixture(800029,true), *catcher=fixture(800030,true);
      thrower->monster_special[0].chance=100; thrower->monster_special[0].die=1;
      thrower->monster_special[0].dc=10; thrower->monster_special[0].recharge=1;
      catcher->monster_rock_catching=1; catcher->points.size=catcher->real_points.size=SIZE_LARGE;
      FIGHTING(thrower)=catcher; world[0].light++;
      for (j=0;j<100 && !catcher->char_specials.monster_rock_catch_ready;j++) {
        event_cancel_specific(thrower,eSTANDARDACTION); thrower->char_specials.monster_special_ready[0]=0;
        monster_rock_trample_round(thrower,0);
      }
      assert(catcher->char_specials.monster_rock_catch_ready==fixture_time+6);
      FIGHTING(thrower)=NULL; world[0].light--;
    }
    {
      int oldsun=weather_info.sunlight, oldsky=weather_info.sky;
      world[0].sector_type=SECT_FIELD; weather_info.sunlight=SUN_LIGHT; weather_info.sky=SKY_CLOUDLESS;
      assert(IN_SUNLIGHT(beast)); affect_update(); assert(affected_by_spell(beast,AFFECT_MONSTER_SUNLIGHT));
      assert(hit(beast,attacker,TYPE_HIT,DAM_BLUDGEON,0,ATTACK_TYPE_UNARMED)==0);
      world[0].sector_type=SECT_INSIDE; weather_info.sunlight=oldsun; weather_info.sky=oldsky;
      affect_update(); assert(!affected_by_spell(beast,AFFECT_MONSTER_SUNLIGHT));
    }
    for (j=0;j<7;j++) { char command[32]; snprintf(command,sizeof(command),"delete %s",choices[j]); medit_parse(d,command); }
    assert(!beast->monster_rock_catching && !beast->monster_spell_resistance && !beast->monster_split_types &&
           !beast->monster_sunlight_powerless && !beast->monster_water_dependency && !GET_RESISTANCES(beast,DAM_FIRE) && !GET_RESISTANCES(beast,DAM_COLD));
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(8000211,true), *victim=fixture(8000212,false);
    struct descriptor_data *d=victim->desc; char open[]="t", category[]="3",quit[]="q";
    char choices[][3]={"1","2","3","4","5","6","7"};
    char enabled[]="enabled 1",range[]="range 60",dc[]="dc 25";
    char *contents=NULL; size_t length=0; FILE *out; int j;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,category);
    for (j=0;j<7;j++) { medit_parse(d,choices[j]);
      medit_parse(d,j==1 || j==2 || j==6 ? range : j==5 ? dc : enabled); medit_parse(d,quit); }
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterSenses: 0 1\n") && strstr(contents,"MonsterSenses: 1 60\n") &&
      strstr(contents,"MonsterSenses: 2 60\n") && strstr(contents,"MonsterSenses: 4 1\n") &&
      strstr(contents,"MonsterSenses: 5 1\n") && strstr(contents,"MonsterSenses: 6 25\n") &&
      strstr(contents,"MonsterSenses: 7 60\n")); free(contents);
    assert(!is_flanked(victim,beast) && has_blindsense(beast) && has_blindsight(beast) &&
      can_blindsense_creature(beast,victim) && can_blindsight_creature(beast,victim) && char_has_ultra(beast));
    beast->monster_senses[6]=100;
    assert(!concentration_check(victim,PSIONIC_MIND_THRUST));
    for (j=0;j<7;j++) { char command[32]; snprintf(command,sizeof(command),"delete %s",choices[j]); medit_parse(d,command); }
    assert(!beast->monster_senses[0] && !beast->monster_senses[1] && !beast->monster_senses[2] &&
      !beast->monster_senses[4] && !beast->monster_senses[5] && !beast->monster_senses[6] && !beast->monster_senses[7]);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(8000221,true), *victim=fixture(8000222,false);
    struct descriptor_data *d=victim->desc; char open[]="t",category[]="3",quit[]="q";
    char choices[][4]={"8","9","10","11","12"};
    char dc[]="dc 100",range[]="range 60",animal[]="animal 1";
    char *contents=NULL; size_t length=0; FILE *out; int j;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,category);
    for (j=0;j<5;j++) { medit_parse(d,choices[j]);
      medit_parse(d,j==0 ? dc : j<4 ? range : animal); medit_parse(d,quit); }
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterSenses: 8 100\n") && strstr(contents,"MonsterSenses: 9 60\n") &&
      strstr(contents,"MonsterSenses: 10 60\n") && strstr(contents,"MonsterSenses: 11 60\n") &&
      !strstr(contents,"MonsterSenses: 12 ") && strstr(contents,"MonsterSenses: 13 1\n")); free(contents);
    {
      struct char_data *wolf=fixture(8000223,true);
      free(wolf->player.name); wolf->player.name=strdup("wolf");
      GET_REAL_RACE(wolf)=RACE_TYPE_ANIMAL; GET_LEVEL(wolf)=1;
      GET_LEVEL(beast)=40; FIGHTING(beast)=wolf; FIGHTING(wolf)=beast;
      assert(mob_animal_empathy(beast,wolf));
      assert(!FIGHTING(beast) && !FIGHTING(wolf));
      assert(!mob_animal_empathy(beast,wolf));
    }
    GET_LEVEL(beast)=40; FIGHTING(beast)=victim;
    monster_frightful_presence(beast);
    assert(affected_by_spell(victim,AFFECT_MONSTER_FRIGHTFUL_IMMUNITY));
    if (affected_by_spell(victim,AFFECT_MONSTER_FRIGHTFUL_SHAKEN))
      affect_from_char(victim,AFFECT_MONSTER_FRIGHTFUL_SHAKEN);
    monster_frightful_presence(beast);
    assert(!affected_by_spell(victim,AFFECT_MONSTER_FRIGHTFUL_SHAKEN));
    FIGHTING(beast)=NULL;
    assert(can_lifesense_creature(beast,victim));
    SET_BIT_AR(AFF_FLAGS(victim),AFF_INVISIBLE); SET_BIT_AR(AFF_FLAGS(beast),AFF_BLIND);
    assert(CAN_SEE(beast,victim));
    REMOVE_BIT_AR(AFF_FLAGS(beast),AFF_BLIND); REMOVE_BIT_AR(AFF_FLAGS(victim),AFF_INVISIBLE);
    beast->monster_senses[11]=0; world[0].sector_type=SECT_UNDERWATER;
    assert(can_blindsense_creature(beast,victim)); world[0].sector_type=SECT_INSIDE;
    assert(!can_blindsense_creature(beast,victim));
    SET_BIT_AR(AFF_FLAGS(victim),AFF_HIDE); world[0].sector_type=SECT_FOREST;
    assert(can_see_hidden(beast,victim)); REMOVE_BIT_AR(AFF_FLAGS(victim),AFF_HIDE);
    world[0].sector_type=SECT_INSIDE;
    for (j=0;j<5;j++) { char command[32]; snprintf(command,sizeof(command),"delete %s",choices[j]); medit_parse(d,command); }
    assert(!beast->monster_senses[8] && !beast->monster_senses[9] && !beast->monster_senses[10] &&
      !beast->monster_senses[11] && !beast->monster_senses[12] && !beast->monster_senses[13]);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(8000231,true), *victim=fixture(8000232,false);
    struct descriptor_data *d=victim->desc; char open[]="t",category[]="3",quit[]="q";
    char choices[][4]={"13","14","15","16"};
    char dc[]="dc 100",range[]="range 60",pool[]="pool 5",slot[64];
    char *contents=NULL; size_t length=0; FILE *out; int j;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,category);
    for (j=0;j<4;j++) { medit_parse(d,choices[j]);
      if (j==2) { medit_parse(d,pool);
        snprintf(slot,sizeof(slot),"slot 1 %d 2",SPELL_MAGIC_MISSILE); medit_parse(d,slot); }
      else medit_parse(d,j==0 ? dc : range);
      medit_parse(d,quit);
    }
    assert(beast->monster_senses[14]==100 && beast->monster_senses[15]==60 && beast->monster_senses[16]==5 &&
           beast->monster_senses[17]==60 && !beast->monster_senses[18]);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterSenses: 14 100\n") && !strstr(contents,"MonsterSenses: 19 "));
    snprintf(slot,sizeof(slot),"MonsterMagic: 0 0 %d 2\n",SPELL_MAGIC_MISSILE); assert(strstr(contents,slot));
    assert(!strstr(contents,"MonsterMagic: 1 ")); free(contents);
    assert(can_blindsense_creature(beast,victim));
    SET_BIT(ROOM_AFFECTIONS(0),RAFF_OBSCURING_MIST);
    assert(compute_concealment(victim,beast)==0);
    beast->monster_senses[15]=0; assert(compute_concealment(victim,beast)>=20);
    REMOVE_BIT(ROOM_AFFECTIONS(0),RAFF_OBSCURING_MIST); beast->monster_senses[15]=60;
    beast->monster_senses[14]=0;
    beast->monster_senses[14]=100; assert(!concentration_check(victim,PSIONIC_MIND_THRUST));
    beast->monster_senses[14]=0; FIGHTING(beast)=victim;
    beast->player.short_descr=strdup("a test monster");
    assert(mob_try_monster_magic(beast));
    assert(beast->char_specials.monster_psychic_spent==2);
    resetCastingData(beast); event_cancel_specific(beast,eSTANDARDACTION);
    beast->char_specials.monster_psychic_spent=5;
    assert(!mob_try_monster_magic(beast));
    FIGHTING(beast)=NULL; beast->monster_senses[14]=100;
    for (j=0;j<4;j++) { char command[32]; snprintf(command,sizeof(command),"delete %s",choices[j]); medit_parse(d,command); }
    assert(!beast->monster_senses[14] && !beast->monster_senses[15] && !beast->monster_senses[16] &&
      !beast->monster_senses[17] && !beast->monster_senses[18] && !beast->monster_magic[0].spell);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(8000241,true), *victim=fixture(8000242,false), *animal=fixture(8000243,true), *ally;
    struct descriptor_data *d=victim->desc; char open[]="t",category[]="3",quit[]="q";
    char choices[][4]={"17","18","19","20","21","22"};
    char dc[]="dc 100",range[]="range 60",vnum[]="vnum 1",chance[]="chance 100",count[]="count 1",duration[]="duration 2";
    char *contents=NULL; size_t length=0; FILE *out; int j;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,category);
    for (j=0;j<6;j++) { medit_parse(d,choices[j]);
      if (j==1) { medit_parse(d,vnum); medit_parse(d,chance); medit_parse(d,count); medit_parse(d,duration); }
      else medit_parse(d,j==0 ? dc : range);
      medit_parse(d,quit);
    }
    assert(beast->monster_senses[20]==100 && beast->monster_summon.vnum==1 && beast->monster_senses[22]==60 &&
      beast->monster_senses[23]==60 && beast->monster_senses[24]==60 && beast->monster_senses[25]==60);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterSummon: 1 100 1 2\n") && strstr(contents,"MonsterSenses: 20 100\n") &&
      strstr(contents,"MonsterSenses: 22 60\n") && strstr(contents,"MonsterSenses: 25 60\n")); free(contents);
    assert(can_monster_telepathy(victim,beast));
    assert(can_monster_precise_sense(beast,victim));
    SET_BIT_AR(AFF_FLAGS(victim),AFF_INVISIBLE); SET_BIT_AR(AFF_FLAGS(beast),AFF_BLIND);
    assert(CAN_SEE(beast,victim));
    REMOVE_BIT_AR(AFF_FLAGS(beast),AFF_BLIND); REMOVE_BIT_AR(AFF_FLAGS(victim),AFF_INVISIBLE);
    SET_BIT_AR(AFF_FLAGS(victim),AFF_MIND_BLANK); SET_BIT_AR(AFF_FLAGS(victim),AFF_LEVITATE);
    assert(!can_monster_precise_sense(beast,victim));
    REMOVE_BIT_AR(AFF_FLAGS(victim),AFF_MIND_BLANK); REMOVE_BIT_AR(AFF_FLAGS(victim),AFF_LEVITATE);
    beast->monster_senses[23]=0; assert(can_monster_precise_sense(beast,victim));
    SET_BIT_AR(AFF_FLAGS(victim),AFF_FLYING); assert(!can_monster_precise_sense(beast,victim));
    REMOVE_BIT_AR(AFF_FLAGS(victim),AFF_FLYING); beast->monster_senses[23]=60;
    GET_REAL_RACE(animal)=RACE_TYPE_ANIMAL; assert(monster_unnatural_aura_blocks(animal,beast));
    monster_stench_round(beast);
    assert(affected_by_spell(victim,AFFECT_MONSTER_STENCH_IMMUNITY));
    affect_from_char(victim,AFFECT_MONSTER_STENCH); monster_stench_round(beast);
    assert(!affected_by_spell(victim,AFFECT_MONSTER_STENCH));
    beast->player.short_descr=strdup("a summoner"); FIGHTING(beast)=victim;
    assert(mob_try_monster_summon(beast));
    for (ally=character_list;ally && !(ally->master==beast && ally->char_specials.monster_special_summoned);ally=ally->next) {}
    assert(ally && char_has_mud_event(ally,ePURGEMOB) && FIGHTING(ally)==victim);
    assert(!mob_try_monster_summon(beast));
    FIGHTING(beast)=NULL;
    for (j=0;j<6;j++) { char command[32]; snprintf(command,sizeof(command),"delete %s",choices[j]); medit_parse(d,command); }
    assert(!beast->monster_senses[20] && !beast->monster_summon.vnum && !beast->monster_senses[22] &&
      !beast->monster_senses[23] && !beast->monster_senses[24] && !beast->monster_senses[25]);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(8000251,true), *victim=fixture(8000252,false);
    struct descriptor_data *d=victim->desc; char open[]="t",category[]="4",quit[]="q";
    char enabled[]="enabled 1",speed[]="speed 60",factor[]="factor 4";
    int anatomy_indices[]={0,3,4,6,7,8,9,10,12};
    char *contents=NULL; size_t length=0; FILE *out; int j; char choice[8];
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    medit_parse(d,open); medit_parse(d,category);
    for (j=0;j<9;j++) {
      snprintf(choice,sizeof(choice),"%d",j+1); medit_parse(d,choice);
      medit_parse(d,j==5 ? factor : j==1 || j==3 || j==6 ? speed : enabled);
      medit_parse(d,quit);
    }
    for (j=0;j<9;j++) assert(beast->monster_anatomy[anatomy_indices[j]]);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterAnatomy: 0 1\n") && strstr(contents,"MonsterAnatomy: 6 60\n") &&
      strstr(contents,"MonsterAnatomy: 8 4\n") && strstr(contents,"MonsterAnatomy: 12 1\n")); free(contents);
    assert(has_scuba(beast,0) && can_climb(beast) && is_flying(beast) && get_speed(beast,FALSE)>=60 &&
      monster_no_breath(beast) && monster_breath_limit(beast)==8*GET_CON(beast));
    monster_update_freeze(beast); assert(affected_by_spell(beast,AFFECT_MONSTER_FREEZE) && AFF_FLAGGED(beast,AFF_HIDE));
    FIGHTING(beast)=victim; monster_update_freeze(beast);
    assert(!affected_by_spell(beast,AFFECT_MONSTER_FREEZE)); FIGHTING(beast)=NULL;
    assert(mag_damage(10,victim,beast,NULL,SPELL_GAS_BREATHE,0,SAVING_FORT,CAST_INNATE)==0);
    FIGHTING(beast)=victim;
    beast->monster_anatomy[6]=0; world[0].sector_type=SECT_UNDERWATER; GET_HIT(beast)=1;
    assert(monster_jet_round(beast)); assert(combat_distance(beast,victim)>0);
    FIGHTING(beast)=NULL; world[0].sector_type=SECT_INSIDE;
    beast->monster_anatomy[6]=60;
    for (j=0;j<9;j++) { char command[24]; snprintf(command,sizeof(command),"delete %d",j+1); medit_parse(d,command); }
    for (j=0;j<13;j++) assert(!beast->monster_anatomy[j]);
    free(d->olc); d->olc=NULL;
  }
  {
    struct char_data *beast=fixture(8000261,true), *builder=fixture(8000262,false);
    struct descriptor_data *d=builder->desc; char open[]="p",one[]="1",two[]="2",three[]="3",four[]="4",five[]="5",six[]="6",clear[]="clear",quit[]="q";
    char *contents=NULL; size_t length=0; FILE *out;
    struct char_data *saved_proto=mob_proto; struct index_data *saved_index=mob_index;
    d->olc=calloc(1,sizeof(*d->olc)); OLC_MOB(d)=beast; OLC_MODE(d)=MEDIT_MAIN_MENU;
    GET_LEVEL(beast)=1; GET_REAL_RACE(beast)=RACE_TYPE_ANIMAL; GET_ALIGNMENT(beast)=350; GET_SUBRACE(beast,0)=SUBRACE_AQUATIC;
    GET_RESISTANCES(beast,DAM_FIRE)=25; beast->monster_grab_chance=40;
    SET_BIT_AR(MOB_FLAGS(beast),MOB_SENTINEL);
    medit_parse(d,open);
    {
      char no[]="n";
      captured_preset_output[0]='\0'; capture_preset_output=1;
      medit_parse(d,three); capture_preset_output=0;
      assert(strstr(captured_preset_output,"Chaotic evil") && strstr(captured_preset_output,"fire, acid") && strstr(captured_preset_output,"1d6"));
      assert(!strstr(captured_preset_output,"Regeneration bypass mask"));
      medit_parse(d,no);
      captured_preset_output[0]='\0'; capture_preset_output=1;
      medit_parse(d,five); capture_preset_output=0;
      assert(strstr(captured_preset_output,"spider poison") && strstr(captured_preset_output,"injury"));
      medit_parse(d,no);
    }
    { char no[]="n", invalid[]="maybe", yes[]="y";
      int saved_value=OLC_VAL(d); struct monster_preset_state saved=beast->monster_preset;
      medit_parse(d,one);
      assert(GET_REAL_RACE(beast)==RACE_TYPE_ANIMAL && OLC_VAL(d)==saved_value && !memcmp(&saved,&beast->monster_preset,sizeof(saved)));
      medit_parse(d,invalid); assert(GET_REAL_RACE(beast)==RACE_TYPE_ANIMAL);
      medit_parse(d,no); assert(GET_REAL_RACE(beast)==RACE_TYPE_ANIMAL && OLC_VAL(d)==saved_value);
      medit_parse(d,one); medit_parse(d,yes);
    }
    assert(GET_REAL_RACE(beast)==RACE_TYPE_UNDEAD && beast->monster_dr_amount==5 && beast->monster_dr_bypass==9 &&
      (beast->monster_immunities & MON_IMM_COLD) && beast->monster_negative_affinity && !beast->monster_grab_chance);
    assert(MOB_FLAGGED(beast,MOB_SENTINEL) && MOB_FLAGGED(beast,MOB_AGGRESSIVE));
    SET_BIT_AR(MOB_FLAGS(beast),MOB_NOCHARM); beast->monster_immunities|=MON_IMM_FIRE;
    GET_RESISTANCES(beast,DAM_FIRE)=35;
    medit_parse(d,clear);
    assert(GET_REAL_RACE(beast)==RACE_TYPE_ANIMAL && GET_ALIGNMENT(beast)==350 && GET_SUBRACE(beast,0)==SUBRACE_AQUATIC &&
      GET_RESISTANCES(beast,DAM_FIRE)==35 && beast->monster_grab_chance==40 && beast->monster_immunities==MON_IMM_FIRE &&
      MOB_FLAGGED(beast,MOB_SENTINEL) && MOB_FLAGGED(beast,MOB_NOCHARM) && !MOB_FLAGGED(beast,MOB_AGGRESSIVE));
    {
      char yes[]="yes", ghast[]="34", cube[]="32";
      GET_LEVEL(beast)=21;
      captured_preset_output[0]='\0'; capture_preset_output=1;
      medit_parse(d,five); capture_preset_output=0;
      assert(strstr(captured_preset_output,"0 -> 24") && strstr(captured_preset_output,"0 -> 22"));
      assert(!beast->monster_poison.dc); medit_parse(d,yes);
      assert(beast->monster_poison.dc==24 && beast->monster_special[5].dc==22);
      beast->monster_poison.dc=27; medit_parse(d,clear);
      assert(beast->monster_poison.dc==27 && !beast->monster_special[5].dc);
      beast->monster_poison.dc=0;
      select_monster_preset(d,ghast);
      assert(beast->monster_paralysis.dc==25 && beast->monster_senses[20]==25);
      medit_parse(d,clear);
      GET_LEVEL(beast)=1; select_monster_preset(d,cube);
      assert(beast->monster_paralysis.dc==20 && beast->monster_restriction[0].dc==13);
      medit_parse(d,clear); GET_LEVEL(beast)=120;
      select_monster_preset(d,cube);
      assert(beast->monster_paralysis.dc==80 && beast->monster_restriction[0].dc==73);
      medit_parse(d,clear); GET_LEVEL(beast)=1;
    }
    select_monster_preset(d,two); assert(beast->monster_dr_bypass==10 && AFF_FLAGGED(beast,AFF_STAGGERED));
    select_monster_preset(d,three); assert(!AFF_FLAGGED(beast,AFF_STAGGERED) && beast->monster_regeneration==5 && beast->monster_regen_bypass==3);
    select_monster_preset(d,four); assert(GET_REAL_RACE(beast)==RACE_TYPE_HUMANOID && GET_SUBRACE(beast,0)==SUBRACE_GOBLINOID);
    select_monster_preset(d,five); assert(GET_REAL_RACE(beast)==RACE_TYPE_VERMIN && beast->monster_poison.type==8 &&
      beast->monster_poison.dc==14 && beast->monster_senses[24]==60 && beast->monster_special[5].dc==12);
    {
      int preset_id;
      for (preset_id=7; preset_id<=18; preset_id++) {
        char choice[16];
        snprintf(choice,sizeof(choice),"%d",preset_id); select_monster_preset(d,choice);
        assert(beast->monster_preset.id==preset_id && MOB_FLAGGED(beast,MOB_SENTINEL));
        if (preset_id==7) assert(beast->monster_ferocity && beast->monster_light_sensitivity);
        if (preset_id==9) assert(GET_SUBRACE(beast,0)==SUBRACE_GOBLINOID && beast->monster_senses[17]==30);
        if (preset_id==13) assert(beast->monster_paralysis.dc==13 && beast->monster_paralysis.recharge==5 && beast->monster_channel_resistance==2);
        if (preset_id==14) assert(beast->monster_energy_drain.levels==1 && beast->monster_energy_drain.dc==14);
        if (preset_id==15) assert(beast->monster_grab_chance==100 && beast->monster_natural.claw==2);
        if (preset_id==16) assert(beast->monster_powerful_charge_die==6);
        if (preset_id==17) assert(beast->monster_anatomy[7] && beast->monster_dr_bypass==1 && GET_SUBRACE(beast,0)==SUBRACE_EARTH);
        if (preset_id==18) assert((beast->monster_immunities & MON_IMM_FIRE) && beast->monster_breath.type==1);
      }
    }
    {
      static const int breath[]={4,3,4,2,1,3,4,1,2};
      static const int immunity[]={MON_IMM_ACID,MON_IMM_ELECTRIC,MON_IMM_ACID,MON_IMM_COLD,MON_IMM_FIRE,MON_IMM_ELECTRIC,MON_IMM_ACID,MON_IMM_FIRE,MON_IMM_COLD};
      int preset_id;
      for (preset_id=19; preset_id<=31; preset_id++) {
        char choice[16]; snprintf(choice,sizeof(choice),"%d",preset_id); select_monster_preset(d,choice);
        assert(beast->monster_preset.id==preset_id && MOB_FLAGGED(beast,MOB_SENTINEL));
        if (preset_id<=27) {
          assert(GET_REAL_RACE(beast)==RACE_TYPE_DRAGON && beast->monster_breath.type==breath[preset_id-19]);
          assert((beast->monster_immunities & immunity[preset_id-19]) && beast->monster_anatomy[6]==200);
          assert(MOB_FLAGGED(beast,MOB_AGGRESSIVE)==(preset_id<=22));
          assert(beast->monster_anatomy[12]==(preset_id==19 || preset_id==21 || preset_id==24));
        } else {
          assert(GET_REAL_RACE(beast)==RACE_TYPE_ELEMENTAL && beast->monster_fortification==100 && beast->monster_anatomy[10]);
          assert((beast->monster_immunities & MON_IMM_POISON) && !MOB_FLAGGED(beast,MOB_AGGRESSIVE));
          if (preset_id==28) assert(beast->monster_special[6].die==4 && beast->monster_special[6].dc==11);
          if (preset_id==30) assert((beast->monster_immunities & MON_IMM_FIRE) && beast->monster_burn.die==4);
        }
      }
    }
    {
      int preset_id;
      for (preset_id=32; preset_id<=41; preset_id++) {
        char choice[16]; snprintf(choice,sizeof(choice),"%d",preset_id); select_monster_preset(d,choice);
        assert(beast->monster_preset.id==preset_id && MOB_FLAGGED(beast,MOB_SENTINEL));
        assert(MOB_FLAGGED(beast,MOB_AGGRESSIVE));
        if (preset_id==32) assert(GET_REAL_RACE(beast)==RACE_TYPE_OOZE && beast->monster_amorphous && beast->monster_senses[2]==60 && beast->monster_restriction[0].chance==100 && beast->monster_paralysis.recharge==5);
        if (preset_id==33) assert(GET_REAL_RACE(beast)==RACE_TYPE_ABERRATION && beast->monster_paralysis.dc==13 && beast->monster_anatomy[3]==15);
        if (preset_id>=34) assert(GET_REAL_RACE(beast)==RACE_TYPE_UNDEAD && beast->monster_negative_affinity && (beast->monster_immunities & MON_IMM_PARALYSIS));
        if (preset_id==34) assert(beast->monster_senses[20]==15 && beast->monster_paralysis.dc==15);
        if (preset_id==35) assert(beast->monster_incorporeal && beast->monster_sunlight_powerless && beast->monster_ability_damage.ability==3 && beast->monster_ability_damage.drain);
        if (preset_id==36) assert(beast->monster_incorporeal && beast->monster_energy_drain.levels==2);
        if (preset_id==37 || preset_id==38) assert(GET_SUBRACE(beast,0)==SUBRACE_VAMPIRE && beast->monster_blood_drain.sides==4 && beast->monster_fast_healing);
        if (preset_id==39) assert(beast->monster_disease.type==DISEASE_MUMMY_ROT && beast->monster_disease.dc==16 && GET_RESISTANCES(beast,DAM_FIRE)==-50);
        if (preset_id==40) assert(beast->monster_ability_damage.ability==1 && !beast->monster_ability_damage.drain);
        if (preset_id==41) assert((beast->monster_immunities & MON_IMM_COLD) && beast->monster_paralysis.dc==18);
      }
    }
    {
      int preset_id;
      for (preset_id=42; preset_id<=61; preset_id++) {
        char choice[16]; snprintf(choice,sizeof(choice),"%d",preset_id); select_monster_preset(d,choice);
        assert(beast->monster_preset.id==preset_id && MOB_FLAGGED(beast,MOB_SENTINEL));
        if (preset_id==42 || preset_id==44) assert(beast->monster_special[4].chance==100 && beast->monster_natural.bite);
        if (preset_id==45) assert(beast->monster_pounce && beast->monster_rake_die==4);
        if (preset_id==50) assert(beast->monster_poison.type==2 && beast->monster_grab_chance==100);
        if (preset_id==57) assert(beast->monster_petrify.method==1 && beast->monster_petrify.dc==15);
        if (preset_id==58) assert(beast->monster_ability_damage.ability==2 && beast->monster_petrify.method==3 && beast->monster_petrify.dc==12);
        if (preset_id==59) assert(beast->monster_senses[0] && beast->monster_poison.type==5 && beast->monster_petrify.method==1 && beast->monster_petrify.dc==16);
        if (preset_id==60) assert(beast->monster_poison.type==22 && beast->monster_rake_count==2);
        if (preset_id==61) assert(beast->monster_fast_healing==5 && beast->monster_pounce);
      }
    }
    select_monster_preset(d,six); assert(GET_REAL_RACE(beast)==RACE_TYPE_DRAGON && GET_SUBRACE(beast,0)==SUBRACE_FIRE &&
      GET_RESISTANCES(beast,DAM_COLD)==-50 && (beast->monster_immunities & MON_IMM_FIRE) && beast->monster_breath.type==1);
    out=open_memstream(&contents,&length); assert(out); assert(write_mobile_espec(1,beast,out)>=0); fclose(out);
    assert(strstr(contents,"MonsterPreset: 6\n") && strstr(contents,"MonsterPresetChange: ")); free(contents);
    /* Save and parse a full mobile record, then clear after reopening. */
    beast->player.short_descr=strdup("a preset test mob"); beast->player.long_descr=strdup("A test mob is here.");
    beast->player.description=strdup("A test mob.");
    out=tmpfile(); assert(out); assert(write_mobile_record(900001,beast,out)); fputs("$\n",out); rewind(out);
    { char header[64]; assert(fgets(header,sizeof(header),out)); }
    mob_proto=calloc(9,sizeof(*mob_proto)); mob_index=calloc(9,sizeof(*mob_index)); assert(mob_proto && mob_index);
    parse_mobile(out,900001); fclose(out);
    assert(mob_proto[0].monster_preset.id==6 && mob_proto[0].monster_preset.count>0 && mob_proto[0].monster_breath.type==1);
    OLC_MOB(d)=&mob_proto[0]; medit_parse(d,clear);
    assert(GET_REAL_RACE(&mob_proto[0])==RACE_TYPE_ANIMAL && GET_ALIGNMENT(&mob_proto[0])==350 &&
      GET_SUBRACE(&mob_proto[0],0)==SUBRACE_AQUATIC && GET_RESISTANCES(&mob_proto[0],DAM_FIRE)==35 &&
      mob_proto[0].monster_grab_chance==40 && !mob_proto[0].monster_breath.type && mob_proto[0].monster_immunities==MON_IMM_FIRE);
    /* New preset field keys also survive a full save and reload. */
    OLC_MOB(d)=beast; { char gargoyle[]="17"; select_monster_preset(d,gargoyle); }
    out=tmpfile(); assert(out); assert(write_mobile_record(900002,beast,out)); fputs("$\n",out); rewind(out);
    { char header[64]; assert(fgets(header,sizeof(header),out)); }
    parse_mobile(out,900002); fclose(out);
    assert(mob_proto[1].monster_preset.id==17 && mob_proto[1].monster_anatomy[7]);
    OLC_MOB(d)=&mob_proto[1]; medit_parse(d,clear);
    assert(!mob_proto[1].monster_anatomy[7] && GET_REAL_RACE(&mob_proto[1])==RACE_TYPE_ANIMAL);
    OLC_MOB(d)=beast; { char air[]="28"; select_monster_preset(d,air); }
    out=tmpfile(); assert(out); assert(write_mobile_record(900003,beast,out)); fputs("$\n",out); rewind(out);
    { char header[64]; assert(fgets(header,sizeof(header),out)); }
    parse_mobile(out,900003); fclose(out);
    assert(mob_proto[2].monster_preset.id==28 && mob_proto[2].monster_special[6].dc==11 && mob_proto[2].monster_fortification==100);
    OLC_MOB(d)=&mob_proto[2]; medit_parse(d,clear);
    assert(!mob_proto[2].monster_special[6].dc && !mob_proto[2].monster_fortification && GET_REAL_RACE(&mob_proto[2])==RACE_TYPE_ANIMAL);
    OLC_MOB(d)=beast; { char black[]="19"; select_monster_preset(d,black); }
    out=tmpfile(); assert(out); assert(write_mobile_record(900004,beast,out)); fputs("$\n",out); rewind(out);
    { char header[64]; assert(fgets(header,sizeof(header),out)); }
    parse_mobile(out,900004); fclose(out);
    assert(mob_proto[3].monster_preset.id==19 && mob_proto[3].monster_anatomy[12]);
    OLC_MOB(d)=&mob_proto[3]; medit_parse(d,clear);
    assert(!mob_proto[3].monster_anatomy[12] && GET_REAL_RACE(&mob_proto[3])==RACE_TYPE_ANIMAL);
    OLC_MOB(d)=beast; { char cube[]="32"; select_monster_preset(d,cube); }
    out=tmpfile(); assert(out); assert(write_mobile_record(900005,beast,out)); fputs("$\n",out); rewind(out);
    { char header[64]; assert(fgets(header,sizeof(header),out)); }
    parse_mobile(out,900005); fclose(out);
    assert(mob_proto[4].monster_preset.id==32 && mob_proto[4].monster_amorphous && mob_proto[4].monster_restriction[0].dc==13);
    OLC_MOB(d)=&mob_proto[4]; mob_proto[4].monster_senses[2]=90; medit_parse(d,clear);
    assert(!mob_proto[4].monster_amorphous && !mob_proto[4].monster_restriction[0].dc && mob_proto[4].monster_senses[2]==90 && GET_REAL_RACE(&mob_proto[4])==RACE_TYPE_ANIMAL);
    OLC_MOB(d)=beast; GET_LEVEL(beast)=21; { char mummy[]="39"; select_monster_preset(d,mummy); }
    out=tmpfile(); assert(out); assert(write_mobile_record(900006,beast,out)); fputs("$\n",out); rewind(out);
    { char header[64]; assert(fgets(header,sizeof(header),out)); }
    parse_mobile(out,900006); fclose(out);
    assert(mob_proto[5].monster_preset.id==39 && mob_proto[5].monster_disease.type==DISEASE_MUMMY_ROT && mob_proto[5].monster_disease.dc==26);
    OLC_MOB(d)=&mob_proto[5]; medit_parse(d,clear);
    assert(!mob_proto[5].monster_disease.type && !mob_proto[5].monster_disease.dc && GET_REAL_RACE(&mob_proto[5])==RACE_TYPE_ANIMAL);
    OLC_MOB(d)=beast; GET_LEVEL(beast)=1; { char scorpion[]="50"; select_monster_preset(d,scorpion); }
    out=tmpfile(); assert(out); assert(write_mobile_record(900007,beast,out)); fputs("$\n",out); rewind(out);
    { char header[64]; assert(fgets(header,sizeof(header),out)); }
    parse_mobile(out,900007); fclose(out);
    assert(mob_proto[6].monster_preset.id==50 && mob_proto[6].monster_constrict_die==6);
    OLC_MOB(d)=&mob_proto[6]; medit_parse(d,clear);
    assert(!mob_proto[6].monster_constrict_die && GET_REAL_RACE(&mob_proto[6])==RACE_TYPE_ANIMAL);
    OLC_MOB(d)=beast; { char lion[]="45"; select_monster_preset(d,lion); }
    out=tmpfile(); assert(out); assert(write_mobile_record(900008,beast,out)); fputs("$\n",out); rewind(out);
    { char header[64]; assert(fgets(header,sizeof(header),out)); }
    parse_mobile(out,900008); fclose(out);
    assert(mob_proto[7].monster_preset.id==45 && mob_proto[7].monster_pounce && mob_proto[7].monster_rake_die==4);
    OLC_MOB(d)=&mob_proto[7]; medit_parse(d,clear);
    assert(!mob_proto[7].monster_pounce && !mob_proto[7].monster_rake_die);
    OLC_MOB(d)=beast; GET_LEVEL(beast)=21; { char basilisk[]="57"; select_monster_preset(d,basilisk); }
    assert(beast->monster_petrify.method==1 && beast->monster_petrify.dc==25);
    out=tmpfile(); assert(out); assert(write_mobile_record(900009,beast,out)); fputs("$\n",out); rewind(out);
    { char header[64]; assert(fgets(header,sizeof(header),out)); }
    parse_mobile(out,900009); fclose(out);
    assert(mob_proto[8].monster_preset.id==57 && mob_proto[8].monster_petrify.method==1 && mob_proto[8].monster_petrify.dc==25);
    OLC_MOB(d)=&mob_proto[8]; medit_parse(d,clear); assert(!mob_proto[8].monster_petrify.method && !mob_proto[8].monster_petrify.dc);
    OLC_MOB(d)=beast; free(mob_proto); free(mob_index); mob_proto=saved_proto; mob_index=saved_index;
    medit_parse(d,quit); free(d->olc); d->olc=NULL;
  }
  puts("PASS: monster offenses, persistence, configuration and deletion");
  return 0;
}
