/* Deterministic outer native services for shared/undead module tests. */
#include "fight.h"
#include "oasis.h"
#include "mud_event.h"
#include "evolutions.h"
static bool undead_sunlight,undead_resists,undead_immune,undead_fear_immune;
static int undead_last_dc,undead_last_save_spell,undead_damage,undead_damage_type,undead_damage_calls,undead_pets;
static int undead_scripted_saves[2],undead_save_spells[2],undead_save_count,undead_save_index;
static bool undead_corpse_consumed;
bool is_room_in_sunlight(room_rnum room) { (void)room;return undead_sunlight; }
int char_has_evolution(struct char_data *ch,int evolution) { (void)ch;(void)evolution;return 0; }
int get_feat_value(struct char_data *ch,int feat) { return MAX(HAS_REAL_FEAT(ch,feat),epic_destiny_undead_feat(ch,feat)); }
void new_affect(struct affected_type *af) { memset(af,0,sizeof(*af)); }
int savingthrow_destiny(struct char_data *ch,struct char_data *vict,int type,int dc,int spell)
{ (void)ch;(void)vict;(void)type;undead_last_dc=dc;undead_last_save_spell=spell;
  if(undead_save_index<undead_save_count) { int i=undead_save_index++;undead_save_spells[i]=spell;return undead_scripted_saves[i]; }
  return undead_resists; }
sbyte is_immune_fear(struct char_data *ch,struct char_data *vict,sbyte display) { (void)ch;(void)vict;(void)display;return undead_immune || undead_fear_immune; }
sbyte is_immune_mind_affecting(struct char_data *ch,struct char_data *vict,sbyte display) { (void)ch;(void)vict;(void)display;return undead_immune; }
sbyte is_immune_charm(struct char_data *ch,struct char_data *vict,sbyte display) { (void)ch;(void)vict;(void)display;return undead_immune; }
bool paralysis_immunity(struct char_data *ch) { (void)ch;return undead_immune; }
int mag_resistance(struct char_data *ch,struct char_data *vict,int modifier) { (void)ch;(void)vict;(void)modifier;return undead_immune; }
int dice(int count,int size) { return count*size; }
int rand_number(int low,int high) { (void)high;return low; }
int damage(struct char_data *ch,struct char_data *vict,int amount,int attacktype,int type,int offhand)
{ (void)ch;(void)attacktype;(void)offhand;undead_damage=amount;undead_damage_type=type;++undead_damage_calls;GET_HIT(vict)-=amount;return amount; }
bool process_destiny_healing(struct char_data *ch,struct char_data *vict,int hp,int move,int psp)
{ return process_healing(ch,vict,0,hp,move,psp); }
bool weapon_bypasses_dr(struct obj_data *weapon,struct damage_reduction_type *dr,struct char_data *ch,int type)
{ (void)ch;(void)type;return weapon && ((dr->bypass_cat[0]==DR_BYPASS_CAT_MAGIC && OBJ_FLAGGED(weapon,ITEM_MAGIC)) || (dr->bypass_cat[0]==DR_BYPASS_CAT_MATERIAL && GET_OBJ_MATERIAL(weapon)==dr->bypass_val[0])); }
bool can_blood_drain_target(struct char_data *ch,struct char_data *vict)
{ return IS_LIVING(vict) && !IS_OOZE(vict) && !IS_ELEMENTAL(vict) && (!IS_GOOD(ch) || IS_EVIL(vict) || !IS_SENTIENT(vict)); }
int aoeOK(struct char_data *ch,struct char_data *vict,int spell)
{ (void)spell;return ch!=vict; }
int aoe_effect(struct char_data *ch,int spell,int (*callback)(struct char_data *,struct char_data *,void *),void *data)
{ struct char_data *at,*next;int n=0;for(at=world[IN_ROOM(ch)].people;at;at=next) { next=at->next_in_room;if(aoeOK(ch,at,spell)) n+=callback(ch,at,data); }return n; }
void stop_fighting(struct char_data *ch) { FIGHTING(ch)=NULL; }
bool circle_follow(struct char_data *ch,struct char_data *vict) { (void)ch;(void)vict;return false; }
bool can_add_follower(struct char_data *ch,int prototype) { (void)ch;(void)prototype;return true; }
bool can_add_follower_by_flag(struct char_data *ch,int flag)
{ struct follow_type *f;for(f=ch->followers;f;f=f->next) if(MOB_FLAGGED(f->follower,flag)) return false;return true; }
void add_follower(struct char_data *ch,struct char_data *owner)
{ struct follow_type *f=calloc(1,sizeof(*f));assert(f);f->follower=ch;f->next=owner->followers;owner->followers=f;ch->master=owner; }
void stop_follower(struct char_data *ch)
{ struct follow_type **at=&ch->master->followers,*f;while(*at && (*at)->follower!=ch) at=&(*at)->next;assert(*at);f=*at;*at=f->next;free(f);ch->master=NULL;REMOVE_BIT_AR(AFF_FLAGS(ch),AFF_CHARM); }
struct char_data *read_mobile(mob_vnum id,int mode)
{ struct char_data *pet=calloc(1,sizeof(*pet));(void)id;(void)mode;assert(pet);SET_BIT_AR(MOB_FLAGS(pet),MOB_ISNPC);pet->next=character_list;character_list=pet;++undead_pets;return pet; }
mob_rnum real_mobile(mob_vnum id) { return (mob_rnum)id; }
void autoroll_mob(struct char_data *pet,bool realmode,bool summoned) { (void)realmode;(void)summoned;GET_MAX_HIT(pet)=GET_HIT(pet)=100;GET_POS(pet)=POS_STANDING; }
void char_to_room(struct char_data *ch,room_rnum room) { IN_ROOM(ch)=room;ch->next_in_room=world[room].people;world[room].people=ch; }
void extract_char(struct char_data *ch)
{
  struct char_data **at=&character_list;struct char_data **room=&world[IN_ROOM(ch)].people;
  while(*at && *at!=ch) at=&(*at)->next;
  assert(*at);*at=ch->next;
  while(*room && *room!=ch) room=&(*room)->next_in_room;
  if(*room) *room=ch->next_in_room;
  if(ch->master) stop_follower(ch);
  while(ch->affected) affect_remove(ch,ch->affected);
  --undead_pets;free(ch);
}
struct mud_event_data *new_mud_event(event_id id,void *object,const char *variables)
{ static struct mud_event_data event;(void)id;(void)object;(void)variables;return &event; }
void attach_mud_event(struct mud_event_data *event,long duration) { (void)event;(void)duration; }
struct obj_data *get_obj_in_list_vis(struct char_data *ch,char *name,int *number,struct obj_data *list) { (void)ch;(void)name;(void)number;return list; }
void obj_from_obj(struct obj_data *obj) { (void)obj; }
void obj_to_room(struct obj_data *obj,room_rnum room) { (void)obj;(void)room; }
void extract_obj(struct obj_data *obj) { (void)obj;undead_corpse_consumed=true;world[0].contents=NULL; }
bool wildshape_engine(struct char_data *ch,const char *name,int mode)
{ struct affected_type af={0};assert(mode==2 || mode==3);GET_DISGUISE_RACE(ch)=mode==2 ? RACE_WOLF:!strcmp(name,"brown bear") ? RACE_BROWN_BEAR:!strcmp(name,"rat") ? RACE_RAT:!strcmp(name,"tiger") ? RACE_TIGER:RACE_WOLF;IS_MORPHED(ch)=RACE_TYPE_ANIMAL;SET_BIT_AR(AFF_FLAGS(ch),AFF_WILD_SHAPE);af.spell=SKILL_WILDSHAPE;affect_to_char(ch,&af);return true; }
void wildshape_return(struct char_data *ch)
{ struct affected_type *af,*next;for(af=ch->affected;af;af=next) {next=af->next;if(af->spell==SKILL_WILDSHAPE) affect_remove(ch,af);}ch->destiny_form=0;GET_DISGUISE_RACE(ch)=0;IS_MORPHED(ch)=0;REMOVE_BIT_AR(AFF_FLAGS(ch),AFF_WILD_SHAPE); }

struct sivak_form *active_sivak_form(struct char_data *ch) { (void)ch;return NULL; }
void set_vampire_spawn_feats(struct char_data *ch) { (void)ch; }

struct obj_data *unequip_char(struct char_data *ch,int slot)
{ struct obj_data *obj=GET_EQ(ch,slot);GET_EQ(ch,slot)=NULL;return obj; }
void obj_to_char(struct obj_data *obj,struct char_data *ch)
{ assert(obj);obj->next_content=ch->carrying;ch->carrying=obj; }
