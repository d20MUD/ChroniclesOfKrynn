#ifndef KRYNN_EPIC_DESTINY_UNDEAD_H
#define KRYNN_EPIC_DESTINY_UNDEAD_H
/* Included at the end of utils.h, after the native character accessors.
 * Build-time rollout switch; acquisition and migration remain separately gated. */
#ifndef EPIC_DESTINY_UNDEAD_ENABLED
#define EPIC_DESTINY_UNDEAD_ENABLED 1
#endif
static inline bool epic_destiny_death_knight_identity(struct char_data *ch)
{
  const struct epic_destiny_state *s;
  if(!ch || IS_NPC(ch) || !ch->player_specials || GET_LEVEL(ch)<1 || GET_LEVEL(ch)>=LVL_IMMORT ||
      !IS_EVIL(ch) || ch->player_specials->destiny_load_failed || ch->player_specials->destiny_sql_uncertain ||
      ch->player_specials->destiny_respec_pending) return false;
  s=&ch->player_specials->saved.epic_destiny;
  return s->schema==EPIC_DESTINY_SCHEMA && s->destiny==DESTINY_DEATH_KNIGHT &&
    s->xp>=INT64_C(7000) && s->xp<=EPIC_DESTINY_MAX_XP;
}
static inline int epic_destiny_undead_level(struct char_data *ch,int destiny)
{
  int d;int64_t xp;
  if(!EPIC_DESTINY_UNDEAD_ENABLED || !ch || IS_NPC(ch) || !ch->player_specials ||
      GET_LEVEL(ch)<1 || GET_LEVEL(ch)>=LVL_IMMORT || ch->player_specials->destiny_load_failed ||
      ch->player_specials->saved.epic_destiny.schema!=EPIC_DESTINY_SCHEMA ||
      ch->player_specials->saved.epic_destiny.destiny!=destiny ||
      (destiny!=DESTINY_LICH && destiny!=DESTINY_VAMPIRE)) return 0;
  /* Legacy racial bases are converted in phase 6, never double compensated. */
  if(GET_REAL_RACE(ch)==RACE_LICH || GET_REAL_RACE(ch)==RACE_VAMPIRE) return 0;
  xp=ch->player_specials->saved.epic_destiny.xp;
  if(xp<0 || xp>EPIC_DESTINY_MAX_XP) return 0;
  for(d=10;d>0;--d) if(xp>=INT64_C(3500)*d*(d+1)) return d;
  return 0;
}
static inline int epic_destiny_undead_feat(struct char_data *ch,int feat)
{
  int l=epic_destiny_undead_level(ch,DESTINY_LICH),v=epic_destiny_undead_level(ch,DESTINY_VAMPIRE);
  if(l && feat==FEAT_ULTRAVISION) return 1;
  if(l>=8 && (feat==FEAT_COLD_IMMUNITY || feat==FEAT_ELECTRIC_IMMUNITY)) return 1;
  if(l>=2 && (feat==FEAT_UNARMED_STRIKE || feat==FEAT_IMPROVED_UNARMED_STRIKE)) return 1;
  if(v && feat==FEAT_VAMPIRE_WEAKNESSES) return 1;
  if(v>=9 && (feat==FEAT_ALERTNESS || feat==FEAT_COMBAT_REFLEXES || feat==FEAT_DODGE ||
      feat==FEAT_IMPROVED_INITIATIVE || feat==FEAT_LIGHTNING_REFLEXES || feat==FEAT_TOUGHNESS)) return 1;
  return 0;
}
/* Transformation restrictions are independent of the saved base race. */
static inline bool epic_destiny_undead_item_allowed(struct char_data *ch,struct obj_data *obj)
{
  if(!ch || !obj || IS_NPC(ch) || GET_LEVEL(ch)>=LVL_IMPL) return true;
  return !((OBJ_FLAGGED(obj,ITEM_ANTI_LICH) && IS_LICH(ch)) ||
      (OBJ_FLAGGED(obj,ITEM_ANTI_VAMPIRE) && IS_VAMPIRE(ch)) ||
      (OBJ_FLAGGED(obj,ITEM_VAMPIRE_ONLY) && !IS_VAMPIRE(ch)));
}
void epic_destiny_undead_check_equipment(struct char_data *);
void epic_destiny_death_knight_check_equipment(struct char_data *);
int epic_destiny_undead_stat(struct char_data *,int stat);
int epic_destiny_undead_bonus(struct char_data *,int benefit,int detail);
int epic_destiny_undead_dr(struct char_data *,struct char_data *,struct obj_data *,int type);
int epic_destiny_undead_resistance(struct char_data *,int damage_type);
int epic_destiny_undead_sr(struct char_data *);
bool epic_destiny_undead_use(struct char_data *,const char *argument);
void epic_destiny_undead_pulse(void);
void epic_destiny_undead_cancel(struct char_data *);
bool epic_destiny_undead_survive(struct char_data *,struct char_data *,int damage,unsigned int origin,bool self);
bool epic_destiny_champion_survive(struct char_data *,struct char_data *,int damage,unsigned int origin,bool self);
bool epic_destiny_death_knight_survive(struct char_data *,struct char_data *,int damage,unsigned int origin,bool self,int attack_type);
int epic_destiny_save_dc(struct char_data *);
void epic_destiny_undead_slam(struct char_data *,struct char_data *,bool hit);
#endif
