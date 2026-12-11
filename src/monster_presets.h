/* Builder presets use existing game mechanics; each change is reversible. */
#define MEDIT_MONSTER_PRESET 8923
#define PRESET_FIELDS 95
#define MEDIT_MONSTER_PRESET_CONFIRM 8924
struct monster_preset_info { const char *name, *summary, *source; };
static const struct monster_preset_info monster_presets[] = {
  {"Human Skeleton", "NE undead; cold and undead immunities, darkvision, DR 5/bludgeoning, two claws. Other undead handling follows the game's undead type.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/skeleton-medium/"},
  {"Human Zombie", "NE undead; undead immunities, darkvision, DR 5/slashing and staggered (using the game's approximation). Slam damage remains builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/zombie/"},
  {"Troll", "CE giant; bite and claws, rend, regeneration 5 suppressed by fire or acid. Uses this game's existing rend and regeneration rules.", "https://www.d20pfsrd.com/bestiary/monster-listings/humanoids/giants/troll/"},
  {"Goblin", "NE goblinoid humanoid with darkvision. Equipment, skills and size remain builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/humanoids/goblin/"},
  {"Giant Spider", "Neutral vermin; darkvision, tremorsense, climb, bite, spider poison and web. Poison and web use the game's existing approximations.", "https://www.d20pfsrd.com/bestiary/monster-listings/vermin/spider/giant-spider/"},
  {"Red Dragon", "CE fire dragon; fire immunity, cold vulnerability, dragon senses, flight, bite, claws and fire breath. Breath damage is level-based, with a fixed four-round recharge.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/dragon/chromatic-red/"},
  {"Orc", "CE humanoid; darkvision, light sensitivity and ferocity. The game has no orc subtype; weapons remain builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/humanoids/orcs/"},
  {"Hobgoblin", "LE goblinoid humanoid with darkvision. Weapons and equipment remain builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/humanoids/hobgoblin/"},
  {"Bugbear", "CE goblinoid humanoid with darkvision and scent. Equipment and stealth skills remain builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/humanoids/bugbear/"},
  {"Kobold", "LE reptilian humanoid with darkvision and light sensitivity. Equipment remains builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/humanoids/kobold/"},
  {"Gnoll", "CE humanoid with darkvision. The game has no gnoll subtype; equipment remains builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/humanoids/gnoll/"},
  {"Ogre", "CE giant with darkvision. Weapons and size remain builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/humanoids/giants/ogre/"},
  {"Ghoul", "CE undead; undead immunities, darkvision, channel resistance, bite, claws and recharging paralysis. Ghoul fever and elf immunity are not modeled; paralysis duration is fixed.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/ghoul/"},
  {"Wight", "LE undead; undead immunities, darkvision and energy drain. Spawn creation and slam damage remain builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/wight/"},
  {"Owlbear", "Neutral magical beast with darkvision, scent, bite, claws and grab. Grab uses the game's existing mechanics.", "https://www.d20pfsrd.com/bestiary/monster-listings/magical-beasts/owlbear/"},
  {"Minotaur", "CE monstrous humanoid with darkvision, gore and powerful charge. Charge adds one die of damage; equipment remains builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/monstrous-humanoids/minotaur/"},
  {"Gargoyle", "CE earth monstrous humanoid with darkvision, flight, freeze, bite, claws and DR 10/magic. Gore and freeze use the game's approximations.", "https://www.d20pfsrd.com/bestiary/monster-listings/monstrous-humanoids/gargoyle/"},
  {"Hell Hound", "LE outsider with fire immunity, cold vulnerability, darkvision, scent, bite and fire breath. Breath uses level-based damage and a fixed recharge; fiery bite and lawful subtype are not modeled.", "https://www.d20pfsrd.com/bestiary/monster-listings/outsiders/hell-hound/"},
  {"Black Dragon", "CE water dragon; acid immunity and breath, water breathing, dragon senses, flight, bite and claws. Breath damage is level-based with a fixed recharge.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/dragon/chromatic-black/"},
  {"Blue Dragon", "LE earth dragon; electricity immunity and breath, dragon senses, flight, bite and claws. Breath damage is level-based with a fixed recharge.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/dragon/chromatic-blue/"},
  {"Green Dragon", "LE air dragon; acid immunity and breath, water breathing, dragon senses, flight, bite and claws. Pathfinder uses acid breath; damage is level-based with a fixed recharge.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/dragon/chromatic-green/"},
  {"White Dragon", "CE cold dragon; cold immunity and breath, fire vulnerability, dragon senses, flight, bite and claws. Breath damage is level-based with a fixed recharge.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/dragon/chromatic-white/"},
  {"Brass Dragon", "CG fire dragon; fire immunity and breath, cold vulnerability, dragon senses, flight, bite and claws. Sleep breath is not modeled; breath damage is level-based with a fixed recharge.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/dragon/metallic-brass/"},
  {"Bronze Dragon", "LG water dragon; electricity immunity and breath, water breathing, dragon senses, flight, bite and claws. Repulsion breath is not modeled; breath damage is level-based with a fixed recharge.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/dragon/metallic-bronze/"},
  {"Copper Dragon", "CG earth dragon; acid immunity and breath, dragon senses, flight, bite and claws. Slow breath is not modeled; breath damage is level-based with a fixed recharge.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/dragon/metallic-copper/"},
  {"Gold Dragon", "LG fire dragon; fire immunity and breath, cold vulnerability, dragon senses, flight, bite and claws. Weakening breath is not modeled; breath damage is level-based with a fixed recharge.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/dragon/metallic-gold/"},
  {"Silver Dragon", "LG cold dragon; cold immunity and breath, fire vulnerability, dragon senses, flight, bite and claws. Paralysis breath is not modeled; breath damage is level-based with a fixed recharge.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/dragon/metallic-silver/"},
  {"Air Elemental", "Neutral air elemental; darkvision, no breath, elemental immunities, critical-hit fortification, flight and whirlwind. Whirlwind values are starter defaults; tune them for your mob. Stun immunity is not modeled.", "https://www.d20pfsrd.com/bestiary/monster-listings/outsiders/elemental/elemental-air/"},
  {"Earth Elemental", "Neutral earth elemental; darkvision, no breath, elemental immunities and critical-hit fortification. Earth glide and burrowing are not modeled; slam damage is builder-configured. Stun immunity is not modeled.", "https://www.d20pfsrd.com/bestiary/monster-listings/outsiders/elemental/elemental-earth/"},
  {"Fire Elemental", "Neutral fire elemental; fire immunity, cold vulnerability, darkvision, no breath, elemental immunities, critical-hit fortification and burn. Burn values are starter defaults; tune them for your mob. Stun immunity is not modeled.", "https://www.d20pfsrd.com/bestiary/monster-listings/outsiders/elemental/elemental-fire/"},
  {"Water Elemental", "Neutral water elemental; darkvision, no breath, elemental immunities and critical-hit fortification. Vortex and water mastery are not modeled; slam damage is builder-configured. Stun immunity is not modeled.", "https://www.d20pfsrd.com/bestiary/monster-listings/outsiders/elemental/elemental-water/"},
  {"Gelatinous Cube", "Neutral ooze; electricity and ooze immunities, amorphous, blindsight, engulf and recharging paralysis. Engulf deals acid damage; engulf and paralysis are approximations. Slam acid and transparency require builder configuration.", "https://www.d20pfsrd.com/bestiary/monster-listings/oozes/gelatinous-cube/"},
  {"Carrion Crawler", "Neutral aberration; darkvision, scent, climb and recharging paralysis. Tentacle attacks and duration are approximated by the existing attack system.", "https://dndtools.one/index.php/monsters-npcs/carrion-crawler-39"},
  {"Ghast", "CE undead; darkvision, undead immunities, channel resistance, bite, claws, stench and recharging paralysis. Stench radius and paralysis duration follow game mechanics; ghoul fever is not modeled.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/ghoul/ghoul-ghast/"},
  {"Wraith", "LE incorporeal undead; darkvision, lifesense, unnatural aura, sunlight powerlessness, flight and Constitution drain. Touch damage and spawn creation are not modeled; drain uses the game's rules.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/wraith/"},
  {"Spectre", "LE incorporeal undead; darkvision, unnatural aura, sunlight powerlessness, flight and energy drain. Touch damage, resurrection vulnerability and spawn creation are not modeled.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/spectre/"},
  {"Vampire", "Evil undead; darkvision, vampire subtype, channel resistance, fast healing, DR, cold and electricity resistance, energy and blood drain. DR uses silver alone; resistances are percentages. Domination, spawn, transformation and vampire sunlight destruction are not modeled; DC is a starter value.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/vampire/"},
  {"Vampire Spawn", "LE undead; darkvision, vampire subtype, channel resistance, fast healing, DR/silver, cold and electricity resistance, energy and blood drain. Resistances are percentages; domination, transformation and vampire sunlight destruction are not modeled.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/vampire/vampire-spawn/"},
  {"Mummy", "LE undead; undead immunities, darkvision, DR 5, fire vulnerability and mummy rot. Despair and slam damage are not modeled; rot follows the game's disease rules.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/mummy/"},
  {"Shadow", "CE incorporeal undead; darkvision, channel resistance, flight and Strength damage. Damage permits a save under the game's rules; touch and spawn creation are not modeled.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/shadow/"},
  {"Lich", "Evil undead; undead, cold and electricity immunities, channel resistance, DR and recharging paralysis. DR uses bludgeoning alone; phylactery, fear aura and spells require separate configuration. DC is a starter value.", "https://www.d20pfsrd.com/bestiary/monster-listings/undead/lich/"},
  {"Wolf", "Neutral animal; bite, scent and trip.", "https://www.d20pfsrd.com/bestiary/monster-listings/animals/canines/wolf/"},
  {"Dire Wolf", "Neutral animal; bite, scent and trip.", "https://www.d20pfsrd.com/bestiary/monster-listings/animals/canines/wolf/dire-wolf/"},
  {"Worg", "NE magical beast; darkvision, bite, scent and trip.", "https://www.d20pfsrd.com/bestiary/monster-listings/magical-beasts/worg/"},
  {"Lion", "Neutral animal; bite, claws, scent, grab, pounce and rake.", "https://www.d20pfsrd.com/bestiary/monster-listings/animals/felines/cat-great/lion/"},
  {"Tiger", "Neutral animal; bite, claws, scent, grab, pounce and rake.", "https://www.d20pfsrd.com/bestiary/monster-listings/animals/felines/cat-great/tiger/"},
  {"Brown Bear", "Neutral animal; bite, claws, scent and grab.", "https://www.d20pfsrd.com/bestiary/monster-listings/animals/bear/brown-grizzly-bear/"},
  {"Dire Rat", "Neutral animal; bite and scent. Disease is builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/animals/rat/dire-rat/"},
  {"Boar", "Neutral animal; gore, scent and ferocity.", "https://www.d20pfsrd.com/bestiary/monster-listings/animals/boar/"},
  {"Giant Scorpion", "Neutral vermin; darkvision, tremorsense, grab, constrict and scorpion poison. Sting and claw attacks use existing poison and grapple approximations.", "https://www.d20pfsrd.com/bestiary/monster-listings/vermin/scorpion/scorpion-giant/"},
  {"Giant Centipede", "Neutral vermin; darkvision, climb, bite and centipede poison.", "https://www.d20pfsrd.com/bestiary/monster-listings/vermin/centipede/centipede-giant/"},
  {"Giant Wasp", "Neutral vermin; darkvision, flight and wasp poison. Sting uses the existing poison approximation.", "https://www.d20pfsrd.com/bestiary/monster-listings/vermin/bees-and-wasps/wasp/wasp-giant/"},
  {"Giant Viper", "Neutral animal; bite, scent and snake poison. Poison uses the existing approximation.", "https://www.d20pfsrd.com/bestiary/monster-listings/animals/snake/snake-viper/"},
  {"Griffon", "Neutral magical beast; darkvision, flight, bite and claws. Pounce and rake use existing game mechanics.", "https://www.d20pfsrd.com/bestiary/monster-listings/magical-beasts/griffon/"},
  {"Pegasus", "CG magical beast; darkvision, scent and flight. Hoof attacks are builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/magical-beasts/pegasus/"},
  {"Unicorn", "CG magical beast; darkvision, scent, gore and charge. Hooves and magical abilities are builder-configured.", "https://www.d20pfsrd.com/bestiary/monster-listings/magical-beasts/unicorn/"},
  {"Basilisk", "Neutral magical beast; darkvision, bite and petrifying gaze.", "https://www.d20pfsrd.com/bestiary/monster-listings/magical-beasts/basilisk/"},
  {"Cockatrice", "Neutral magical beast; darkvision, flight, bite and Dexterity damage. A hit can also petrify directly using the game's attack mechanic.", "https://www.d20pfsrd.com/bestiary/monster-listings/magical-beasts/cockatrice/"},
  {"Medusa", "LE monstrous humanoid; all-around vision, darkvision, bite and snake poison. Petrifying gaze uses the game's gaze mechanic.", "https://www.d20pfsrd.com/bestiary/monster-listings/monstrous-humanoids/medusa/"},
  {"Wyvern", "Neutral dragon; darkvision, scent, flight, bite, grab, rake and wyvern poison. Poison may trigger on other attacks.", "https://www.d20pfsrd.com/bestiary/monster-listings/dragons/wyvern/"},
  {"Hydra", "Neutral magical beast; darkvision, scent, pounce, fast healing and four bites. Extra heads and head regrowth are not modeled.", "https://www.d20pfsrd.com/bestiary/monster-listings/magical-beasts/hydra/"}
};
#define NUM_MONSTER_PRESETS ((int)(sizeof(monster_presets)/sizeof(monster_presets[0])))

/* The field keys are a stable on-disk format. Never renumber them. */
static int monster_preset_field(struct char_data *mob, int field, bool set, int value)
{
#define PF(n, x) case n: if (set) (x)=value; return (x)
  if (field>=100 && field<100+NUM_AFF_FLAGS) {
    int flag=field-100;
    if (set) { if (value) SET_BIT_AR(AFF_FLAGS(mob),flag); else REMOVE_BIT_AR(AFF_FLAGS(mob),flag); }
    return AFF_FLAGGED(mob,flag) ? 1 : 0;
  }
  if (field>=400 && field<400+NUM_MOB_FLAGS) {
    int flag=field-400;
    if (set) { if (value) SET_BIT_AR(MOB_FLAGS(mob),flag); else REMOVE_BIT_AR(MOB_FLAGS(mob),flag); }
    return MOB_FLAGGED(mob,flag) ? 1 : 0;
  }
  if (field>=600 && field<609) {
    int mask=1<<(field-600);
    if (set) { if (value) mob->monster_immunities|=mask; else mob->monster_immunities&=~mask; }
    return (mob->monster_immunities & mask) ? 1 : 0;
  }
  switch (field) {
    PF(1,GET_REAL_RACE(mob)); PF(2,GET_ALIGNMENT(mob));
    PF(3,GET_SUBRACE(mob,0)); PF(4,GET_SUBRACE(mob,1)); PF(5,GET_SUBRACE(mob,2));
    PF(6,GET_RESISTANCES(mob,DAM_FIRE)); PF(7,GET_RESISTANCES(mob,DAM_COLD));
    PF(8,GET_RESISTANCES(mob,DAM_ACID)); PF(9,GET_RESISTANCES(mob,DAM_ELECTRIC)); PF(10,GET_RESISTANCES(mob,DAM_SOUND));
    PF(11,mob->monster_immunities); PF(12,mob->monster_negative_affinity);
    PF(13,mob->monster_dr_amount); PF(14,mob->monster_dr_bypass);
    PF(15,mob->monster_regeneration); PF(16,mob->monster_regen_bypass); PF(17,mob->monster_light_sensitivity);
    PF(18,mob->monster_grab_chance); PF(19,mob->monster_natural.bite); PF(20,mob->monster_natural.claw); PF(21,mob->monster_natural.gore);
    PF(22,mob->monster_poison.type); PF(23,mob->monster_poison.delivery); PF(24,mob->monster_poison.chance);
    PF(25,mob->monster_poison.save); PF(26,mob->monster_poison.dc);
    PF(27,mob->monster_paralysis.chance); PF(28,mob->monster_paralysis.dc); PF(29,mob->monster_paralysis.duration); PF(30,mob->monster_paralysis.recharge);
    PF(31,mob->monster_rend_die); PF(32,mob->monster_breath.type); PF(33,mob->monster_breath.chance); PF(34,mob->monster_breath.recharge);
    PF(35,mob->monster_anatomy[6]); PF(36,mob->monster_anatomy[10]); PF(37,mob->monster_senses[4]); PF(38,mob->monster_senses[5]); PF(39,mob->monster_senses[17]);
    PF(40,mob->monster_channel_resistance); PF(41,mob->monster_fast_healing); PF(42,mob->monster_blood_drain.dice); PF(43,mob->monster_blood_drain.sides);
    PF(44,mob->monster_energy_drain.levels); PF(45,mob->monster_energy_drain.dc);
    PF(46,mob->monster_special[5].chance); PF(47,mob->monster_special[5].die); PF(48,mob->monster_special[5].dc); PF(49,mob->monster_special[5].recharge);
    PF(50,mob->monster_anatomy[3]); PF(51,mob->monster_senses[24]); PF(52,mob->monster_ferocity);
    PF(53,mob->monster_burn.die); PF(54,mob->monster_burn.dc); PF(55,mob->monster_rake_count);
    PF(56,mob->monster_powerful_charge_die); PF(57,mob->monster_anatomy[7]);
    PF(58,mob->monster_special[6].chance); PF(59,mob->monster_special[6].die);
    PF(60,mob->monster_special[6].dc); PF(61,mob->monster_special[6].recharge);
    PF(62,mob->monster_fortification); PF(63,mob->monster_anatomy[12]);
    PF(64,mob->monster_amorphous); PF(65,mob->monster_incorporeal); PF(66,mob->monster_sunlight_powerless);
    PF(67,mob->monster_senses[20]); PF(68,mob->monster_senses[2]); PF(69,mob->monster_senses[11]); PF(70,mob->monster_senses[25]);
    PF(71,mob->monster_ability_damage.ability); PF(72,mob->monster_ability_damage.chance); PF(73,mob->monster_ability_damage.die);
    PF(74,mob->monster_ability_damage.save); PF(75,mob->monster_ability_damage.dc); PF(76,mob->monster_ability_damage.drain);
    PF(77,mob->monster_disease.type); PF(78,mob->monster_disease.chance); PF(79,mob->monster_disease.dc);
    PF(80,mob->monster_restriction[0].chance); PF(81,mob->monster_restriction[0].dc);
    PF(82,mob->monster_restriction[0].die); PF(83,mob->monster_restriction[0].duration);
    PF(84,mob->monster_pounce); PF(85,mob->monster_rake_die); PF(86,mob->monster_special[4].chance);
    PF(87,mob->monster_special[4].die); PF(88,mob->monster_special[4].dc); PF(89,mob->monster_special[4].recharge); PF(90,mob->monster_senses[0]); PF(91,mob->monster_constrict_die); PF(92,mob->monster_petrify.method); PF(93,mob->monster_petrify.chance); PF(94,mob->monster_petrify.save); PF(95,mob->monster_petrify.dc);
    default: return 0;
  }
#undef PF
}

static void monster_preset_clear(struct char_data *mob)
{
  struct monster_preset_state *p=&mob->monster_preset;
  int i;
  for (i=p->count-1;i>=0;i--) {
    struct monster_preset_change *c=&p->changes[i];
    if (monster_preset_field(mob,c->field,FALSE,0)==c->applied)
      monster_preset_field(mob,c->field,TRUE,c->before);
  }
  memset(p,0,sizeof(*p));
}

static void monster_preset_write(struct char_data *mob, int field, int value)
{
  struct monster_preset_state *p=&mob->monster_preset;
  int previous=monster_preset_field(mob,field,FALSE,0);
  if (previous==value || p->count>=MAX_MONSTER_PRESET_CHANGES) return;
  p->changes[p->count].field=field; p->changes[p->count].before=previous;
  p->changes[p->count].applied=value; p->count++;
  monster_preset_field(mob,field,TRUE,value);
}

static void monster_preset_apply(struct char_data *mob, int id)
{
  int v[PRESET_FIELDS+1]={0},i,undead=MON_IMM_POISON|MON_IMM_DISEASE|MON_IMM_PARALYSIS|MON_IMM_SLEEP;
  monster_preset_clear(mob);
  switch (id) {
    case 1: v[1]=RACE_TYPE_UNDEAD; v[2]=-675; v[11]=undead|MON_IMM_COLD; v[12]=1;
      v[13]=5; v[14]=9; v[20]=2; v[36]=1; v[37]=1; break;
    case 2: v[1]=RACE_TYPE_UNDEAD; v[2]=-675; v[11]=undead; v[12]=1;
      v[13]=5; v[14]=10; v[36]=1; v[37]=1; break;
    case 3: v[1]=RACE_TYPE_GIANT; v[2]=-900; v[15]=5; v[16]=3; v[19]=1; v[20]=2; v[31]=6; break;
    case 4: v[1]=RACE_TYPE_HUMANOID; v[2]=-675; v[3]=SUBRACE_GOBLINOID; v[37]=1; break;
    case 5: v[1]=RACE_TYPE_VERMIN; v[19]=1; v[22]=8; v[23]=2; v[24]=100; v[25]=SAVING_FORT; v[26]=14;
      v[37]=1; v[46]=100; v[47]=5; v[48]=12; v[49]=1; v[50]=30; v[51]=60; break;
    case 6: v[1]=RACE_TYPE_DRAGON; v[2]=-900; v[3]=SUBRACE_FIRE; v[7]=-50;
      v[11]=MON_IMM_FIRE|MON_IMM_PARALYSIS|MON_IMM_SLEEP; v[19]=1; v[20]=2;
      v[32]=1; v[33]=100; v[34]=4; v[35]=200; v[38]=1; break;
    case 7: v[1]=RACE_TYPE_HUMANOID; v[2]=-900; v[17]=1; v[37]=1; v[52]=1; break;
    case 8: v[1]=RACE_TYPE_HUMANOID; v[2]=-450; v[3]=SUBRACE_GOBLINOID; v[37]=1; break;
    case 9: v[1]=RACE_TYPE_HUMANOID; v[2]=-900; v[3]=SUBRACE_GOBLINOID; v[37]=1; v[39]=30; break;
    case 10: v[1]=RACE_TYPE_HUMANOID; v[2]=-450; v[3]=SUBRACE_REPTILIAN; v[17]=1; v[37]=1; break;
    case 11: v[1]=RACE_TYPE_HUMANOID; v[2]=-900; v[37]=1; break;
    case 12: v[1]=RACE_TYPE_GIANT; v[2]=-900; v[37]=1; break;
    case 13: v[1]=RACE_TYPE_UNDEAD; v[2]=-900; v[11]=undead; v[12]=1; v[19]=1; v[20]=2;
      v[27]=100; v[28]=13; v[29]=3; v[30]=5; v[36]=1; v[37]=1; v[40]=2; break;
    case 14: v[1]=RACE_TYPE_UNDEAD; v[2]=-450; v[11]=undead; v[12]=1; v[36]=1; v[37]=1; v[44]=1; v[45]=14; break;
    case 15: v[1]=RACE_TYPE_MAGICAL_BEAST; v[18]=100; v[19]=1; v[20]=2; v[37]=1; v[39]=30; break;
    case 16: v[1]=RACE_TYPE_MONSTROUS_HUMANOID; v[2]=-900; v[21]=1; v[37]=1; v[56]=6; break;
    case 17: v[1]=RACE_TYPE_MONSTROUS_HUMANOID; v[2]=-900; v[3]=SUBRACE_EARTH; v[13]=10; v[14]=1;
      v[19]=1; v[20]=2; v[21]=1; v[35]=60; v[37]=1; v[57]=1; break;
    case 18: v[1]=RACE_TYPE_OUTSIDER; v[2]=-450; v[3]=SUBRACE_EVIL; v[4]=SUBRACE_EXTRAPLANAR;
      v[5]=SUBRACE_FIRE; v[7]=-50; v[11]=MON_IMM_FIRE; v[19]=1; v[32]=1; v[33]=100;
      v[34]=5; v[37]=1; v[39]=30; break;
    case 19: case 20: case 21: case 22: case 23: case 24: case 25: case 26: case 27:
      v[1]=RACE_TYPE_DRAGON; v[19]=1; v[20]=2; v[32]=4; v[33]=100; v[34]=4;
      v[35]=200; v[38]=1; v[11]=MON_IMM_PARALYSIS|MON_IMM_SLEEP;
      switch (id) {
        case 19: v[2]=-900; v[3]=SUBRACE_WATER; v[11]|=MON_IMM_ACID; v[63]=1; break;
        case 20: v[2]=-450; v[3]=SUBRACE_EARTH; v[11]|=MON_IMM_ELECTRIC; v[32]=3; break;
        case 21: v[2]=-450; v[3]=SUBRACE_AIR; v[11]|=MON_IMM_ACID; v[63]=1; break;
        case 22: v[2]=-900; v[3]=SUBRACE_COLD; v[11]|=MON_IMM_COLD; v[6]=-50; v[32]=2; break;
        case 23: v[2]=450; v[3]=SUBRACE_FIRE; v[11]|=MON_IMM_FIRE; v[7]=-50; v[32]=1; break;
        case 24: v[2]=900; v[3]=SUBRACE_WATER; v[11]|=MON_IMM_ELECTRIC; v[32]=3; v[63]=1; break;
        case 25: v[2]=450; v[3]=SUBRACE_EARTH; v[11]|=MON_IMM_ACID; break;
        case 26: v[2]=900; v[3]=SUBRACE_FIRE; v[11]|=MON_IMM_FIRE; v[7]=-50; v[32]=1; break;
        case 27: v[2]=900; v[3]=SUBRACE_COLD; v[11]|=MON_IMM_COLD; v[6]=-50; v[32]=2; break;
      }
      break;
    case 28: case 29: case 30: case 31:
      v[1]=RACE_TYPE_ELEMENTAL; v[4]=SUBRACE_EXTRAPLANAR;
      v[11]=MON_IMM_POISON|MON_IMM_PARALYSIS|MON_IMM_SLEEP;
      v[36]=1; v[37]=1; v[62]=100;
      if (id==28) { v[3]=SUBRACE_AIR; v[35]=100; v[58]=100; v[59]=4; v[60]=11; v[61]=4; }
      if (id==29) v[3]=SUBRACE_EARTH;
      if (id==30) { v[3]=SUBRACE_FIRE; v[11]|=MON_IMM_FIRE; v[7]=-50; v[53]=4; v[54]=11; }
      if (id==31) v[3]=SUBRACE_WATER;
      break;
    case 32:
      v[1]=RACE_TYPE_OOZE; v[11]=MON_IMM_ELECTRIC|MON_IMM_POISON|MON_IMM_PARALYSIS|MON_IMM_SLEEP;
      v[27]=100; v[28]=20; v[29]=3; v[30]=5; v[36]=1; v[64]=1; v[68]=60; v[80]=100; v[81]=13; v[82]=6; v[83]=1; break;
    case 33:
      v[1]=RACE_TYPE_ABERRATION; v[19]=1; v[27]=100; v[28]=13; v[29]=3; v[30]=5;
      v[37]=1; v[39]=30; v[50]=15; break;
    case 34: case 35: case 36: case 37: case 38: case 39: case 40: case 41:
      v[1]=RACE_TYPE_UNDEAD; v[2]=-450; v[11]=undead; v[12]=1; v[36]=1; v[37]=1;
      switch (id) {
        case 34: v[2]=-900; v[19]=1; v[20]=2; v[27]=100; v[28]=15; v[29]=3; v[30]=5; v[40]=2; v[67]=15; break;
        case 35: v[3]=SUBRACE_INCORPOREAL; v[35]=60; v[40]=2; v[65]=1; v[66]=1; v[69]=60; v[70]=30;
          v[71]=3; v[72]=100; v[73]=6; v[74]=SAVING_FORT; v[75]=17; v[76]=1; break;
        case 36: v[3]=SUBRACE_INCORPOREAL; v[35]=80; v[40]=2; v[44]=2; v[45]=16; v[65]=1; v[66]=1; v[70]=30; break;
        case 37: case 38:
          v[3]=SUBRACE_VAMPIRE; v[7]=10; v[9]=10; v[13]=(id==37 ? 10 : 5); v[14]=2;
          v[18]=100; v[40]=(id==37 ? 4 : 2); v[41]=(id==37 ? 5 : 2); v[42]=1; v[43]=4;
          v[44]=(id==37 ? 2 : 1); v[45]=(id==37 ? 18 : 14); v[50]=30; break;
        case 39: v[6]=-50; v[13]=5; v[77]=DISEASE_MUMMY_ROT; v[78]=100; v[79]=16; break;
        case 40: v[2]=-900; v[3]=SUBRACE_INCORPOREAL; v[35]=40; v[40]=2; v[65]=1;
          v[71]=1; v[72]=100; v[73]=6; v[74]=SAVING_FORT; v[75]=15; break;
        case 41: v[2]=-675; v[11]|=MON_IMM_COLD|MON_IMM_ELECTRIC; v[13]=15; v[14]=9;
          v[27]=100; v[28]=18; v[29]=3; v[30]=5; v[40]=4; break;
      }
      break;
    case 42: case 43: case 44:
      v[1]=(id==44 ? RACE_TYPE_MAGICAL_BEAST : RACE_TYPE_ANIMAL); v[2]=(id==44 ? -675 : 0);
      v[19]=1; v[39]=30; v[37]=(id==44); v[86]=100; v[87]=1; v[88]=10; v[89]=1; break;
    case 45: case 46: case 47:
      v[1]=RACE_TYPE_ANIMAL; v[18]=100; v[19]=1; v[20]=2; v[39]=30;
      if (id!=47) { v[84]=1; v[55]=2; v[85]=(id==45 ? 4 : 8); } break;
    case 48: v[1]=RACE_TYPE_ANIMAL; v[19]=1; v[39]=30; break;
    case 49: v[1]=RACE_TYPE_ANIMAL; v[21]=1; v[39]=30; v[52]=1; break;
    case 50: case 51: case 52: case 53:
      v[1]=(id==53 ? RACE_TYPE_ANIMAL : RACE_TYPE_VERMIN); v[37]=(id!=53); v[19]=(id==51 || id==53);
      v[18]=(id==50 ? 100 : 0); v[22]=(id==50 ? 2 : id==51 ? 11 : id==52 ? 14 : 5);
      v[23]=2; v[24]=100; v[25]=SAVING_FORT; v[26]=(id==50 ? 17 : id==51 ? 11 : id==52 ? 18 : 11);
      if (id==50) { v[51]=60; v[91]=6; }
      if (id==51) v[50]=40;
      if (id==52) v[35]=60;
      if (id==53) v[39]=30;
      break;
    case 54: v[1]=RACE_TYPE_MAGICAL_BEAST; v[19]=1; v[20]=2; v[35]=80; v[37]=1; v[84]=1; v[55]=2; v[85]=6; break;
    case 55: v[1]=RACE_TYPE_MAGICAL_BEAST; v[2]=450; v[35]=120; v[37]=1; v[39]=30; break;
    case 56: v[1]=RACE_TYPE_MAGICAL_BEAST; v[2]=450; v[21]=1; v[37]=1; v[39]=30; v[56]=6; break;
    case 57: v[1]=RACE_TYPE_MAGICAL_BEAST; v[19]=1; v[37]=1; v[92]=1; v[93]=100; v[95]=15; break;
    case 58: v[1]=RACE_TYPE_MAGICAL_BEAST; v[19]=1; v[35]=60; v[37]=1; v[71]=2; v[72]=100; v[73]=4; v[75]=12; v[92]=3; v[93]=100; v[95]=12; break;
    case 59: v[1]=RACE_TYPE_MONSTROUS_HUMANOID; v[2]=-450; v[19]=1; v[22]=5; v[23]=2; v[24]=100; v[26]=14; v[37]=1; v[90]=1; v[92]=1; v[93]=100; v[95]=16; break;
    case 60: v[1]=RACE_TYPE_DRAGON; v[11]=MON_IMM_PARALYSIS|MON_IMM_SLEEP; v[18]=100; v[19]=1;
      v[22]=22; v[23]=2; v[24]=100; v[26]=17; v[35]=60; v[37]=1; v[39]=30; v[55]=2; v[85]=6; break;
    case 61: v[1]=RACE_TYPE_MAGICAL_BEAST; v[19]=4; v[37]=1; v[39]=30; v[41]=5; v[84]=1; break;
    default: return;
  }
  /* DCs are stored as concrete values: half the mob's level, with level 1
   * retaining each preset's original DC. The editor accepts at most 100. */
  {
    static const int dc_fields[] = {26,28,45,48,54,60,67,75,79,81,88,95};
    int bonus=MAX(0,GET_LEVEL(mob))/2;
    for (i=0;i<(int)(sizeof(dc_fields)/sizeof(dc_fields[0]));i++)
      if (v[dc_fields[i]]>0) v[dc_fields[i]]=MIN(100,v[dc_fields[i]]+bonus);
  }
  mob->monster_preset.id=id;
  for (i=1;i<=PRESET_FIELDS;i++) if (i!=11) monster_preset_write(mob,i,v[i]);
  for (i=0;i<9;i++) monster_preset_write(mob,600+i,(v[11] & (1<<i))!=0);
  monster_preset_write(mob,100+AFF_STAGGERED,id==2);
  monster_preset_write(mob,400+MOB_AGGRESSIVE,id==1 || id==2 || id==3 || id==5 || (id>=6 && id<=18) || (id>=19 && id<=22) || (id>=32 && id<=54) || (id>=57 && id<=61));
}


/* Render saved numeric settings in the same terms as the ability menus. */
static void monster_preset_format_value(int field, int value, char *out, size_t size)
{
  static const char *const races[] = {"Unknown", "Humanoid", "Undead", "Animal", "Dragon", "Giant", "Aberration", "Construct", "Elemental", "Fey", "Magical beast", "Monstrous humanoid", "Ooze", "Outsider", "Plant", "Vermin", "Lycanthrope"};
  static const char *const bypass[] = {"none", "magic", "silver", "cold iron", "adamantine", "good", "evil", "lawful", "chaotic", "bludgeoning", "slashing", "piercing"};
  static const char *const saves[] = {"Fortitude", "Reflex", "Will", "Poison", "Death"};
  static const char *const delivery[] = {"unset", "contact", "injury"};
  static const char *const breaths[] = {"off", "fire", "cold", "electricity", "acid", "gas"};
  static const char *const abilities[] = {"disabled", "Strength", "Dexterity", "Constitution", "Intelligence", "Wisdom", "Charisma"};
  static const char *const diseases[] = {"none", "blinding sickness", "cackle fever", "filth fever", "mindfire", "red ache", "shakes", "slimy doom", "bubonic plague", "demon fever", "devil chills", "leprosy", "mummy rot", "dementia dust"};
  const char *name=NULL;
  int i;
  if (field==1 && value==-1) name="Undefined";
  else if (field==1 && value>=0 && value<17) name=races[value];
  else if (field>=3 && field<=5 && value==-1) name="Undefined";
  else if (field>=3 && field<=5 && value>=0 && value<NUM_SUB_RACES) name=npc_subrace_types[value];
  else if (field==2) name=value>=800 ? "Lawful good" : value>=575 ? "Neutral good" : value>=350 ? "Chaotic good" : value>=125 ? "Lawful neutral" : value> -125 ? "True neutral" : value> -350 ? "Chaotic neutral" : value> -575 ? "Lawful evil" : value> -800 ? "Neutral evil" : "Chaotic evil";
  else if (field==14 && value>=0 && value<12) name=bypass[value];
  else if (field==16 && value>=0 && value<=31) {
    static const char *const elements[]={"fire", "acid", "cold", "electricity", "sonic"};
    size_t used=0;
    out[0]='\0';
    for (i=0;i<5;i++) if (value & (1<<i)) {
      int written=snprintf(out+used,size-used,"%s%s",used ? ", " : "",elements[i]);
      if (written<0 || (size_t)written>=size-used) return;
      used+=(size_t)written;
    }
    if (!used) snprintf(out,size,"none");
    return;
  }
  else if (field==22 && value==0) name="none";
  else if (field==22 && value>0 && value<=POISON_TYPE_END-POISON_TYPE_START+1) name=spell_info[POISON_TYPE_START+value-1].name;
  else if (field==23 && value>=0 && value<3) name=delivery[value];
  else if ((field==25 || field==74 || field==94) && value>=0 && value<5) name=saves[value];
  else if (field==32 && value>=0 && value<6) name=breaths[value];
  else if (field==92 && value>=0 && value<=3) { static const char *const methods[]={"off","gaze","breath","hit"}; name=methods[value]; }
  else if (field==71 && value>=0 && value<7) name=abilities[value];
  else if (field==77 && value>=0 && value<=NUM_MONSTER_DISEASES) name=diseases[value];
  else if (field==12 || field==17 || field==36 || field==37 || field==38 || field==52 || field==57 || field==63 || field==64 || field==65 || field==66 || field==76 || field==84 || field==90) {
    if (value==0 || value==1) name=value ? "on" : "off";
  }
  if (name) snprintf(out,size,"%s",name);
  else if (field==31 || field==43 || field==53 || field==56 || field==59 || field==73 || field==82 || field==85 || field==87 || field==91) {
    if (value>0) snprintf(out,size,"1d%d",value);
    else if (!value) snprintf(out,size,"none");
    else snprintf(out,size,"%d",value);
  } else snprintf(out,size,"%d",value);
}

/* Preview a temporary copy so cancelling never alters the edited mobile or its
 * saved preset history. Applying to the copy also accounts for restoring a
 * previous preset before the new one is applied. */
static void medit_monster_preset_preview(struct descriptor_data *d, int id)
{
  static const char *const labels[] = {
    "", "Race", "Alignment", "Subtype 1", "Subtype 2", "Subtype 3",
    "Fire resistance (%)", "Cold resistance (%)", "Acid resistance (%)", "Electric resistance (%)", "Sonic resistance (%)",
    "Immunities", "Negative energy affinity", "Damage reduction", "DR bypass", "Regeneration", "Regeneration bypass", "Light sensitivity",
    "Grab chance (%)", "Bite attacks", "Claw attacks", "Gore attacks", "Poison type", "Poison delivery", "Poison chance (%)", "Poison save type", "Poison DC",
    "Paralysis chance (%)", "Paralysis DC", "Paralysis duration", "Paralysis recharge", "Rend die", "Breath type", "Breath chance (%)", "Breath recharge",
    "Flight speed", "No breath", "Darkvision", "Dragon senses", "Scent range", "Channel resistance", "Fast healing", "Blood drain dice", "Blood drain die",
    "Energy drain levels", "Energy drain DC", "Web chance (%)", "Web duration", "Web DC", "Web recharge", "Climb speed", "Tremorsense range", "Ferocity",
    "Burn die", "Burn DC", "Rake attacks", "Powerful charge die", "Freeze", "Whirlwind chance (%)", "Whirlwind die", "Whirlwind DC", "Whirlwind recharge",
    "Fortification (%)", "Water breathing", "Amorphous", "Incorporeal", "Sunlight powerlessness", "Stench DC", "Blindsight range", "Lifesense range", "Unnatural aura range",
    "Ability damage ability", "Ability damage chance (%)", "Ability damage die", "Ability damage save", "Ability damage DC", "Ability drain", "Disease type", "Disease chance (%)", "Disease DC",
    "Engulf chance (%)", "Engulf DC", "Engulf acid die", "Engulf duration", "Pounce", "Rake die", "Trip chance (%)", "Trip die", "Trip DC", "Trip recharge", "All-around vision", "Constrict die", "Petrify method", "Petrify chance (%)", "Petrify save", "Petrify DC"
  };
  static const char *const immunities[] = {"Fire", "Cold", "Acid", "Electricity", "Sonic", "Poison", "Disease", "Paralysis", "Sleep"};
  struct char_data *original=OLC_MOB(d), *preview;
  char before_text[128], after_text[128];
  int i, before, after, changes=0;
  preview=malloc(sizeof(*preview));
  if (!preview) { write_to_output(d,"Unable to prepare the preset preview.\r\n"); return; }
  *preview=*original;
  monster_preset_apply(preview,id);
  get_char_colors(d->character);
  write_to_output(d,"\r\n%s--- Confirm %s ---%s\r\n%s\r\nAbility DCs use preset defaults + half the mob level (level 1 adds 0), capped at 100.\r\n%sChanges (current -> resulting):%s\r\n",cyn,monster_presets[id-1].name,nrm,monster_presets[id-1].summary,yel,nrm);
  for (i=1;i<=PRESET_FIELDS;i++) {
    if (i==11) continue;
    before=monster_preset_field(original,i,FALSE,0); after=monster_preset_field(preview,i,FALSE,0);
    if (before==after && !after) continue;
    if (before!=after) changes++;
    monster_preset_format_value(i,before,before_text,sizeof(before_text));
    monster_preset_format_value(i,after,after_text,sizeof(after_text));
    write_to_output(d,"  %s%-27s%s %s -> %s\r\n",grn,labels[i],nrm,before_text,after_text);
  }
  for (i=0;i<9;i++) {
    before=monster_preset_field(original,600+i,FALSE,0); after=monster_preset_field(preview,600+i,FALSE,0);
    if (before!=after || after) { if (before!=after) changes++; write_to_output(d,"  %sImmunity: %-17s%s %s -> %s\r\n",grn,immunities[i],nrm,before?"on":"off",after?"on":"off"); }
  }
  before=AFF_FLAGGED(original,AFF_STAGGERED)!=0; after=AFF_FLAGGED(preview,AFF_STAGGERED)!=0;
  if (before!=after || after) { if (before!=after) changes++; write_to_output(d,"  %sAFF staggered%s               %s -> %s\r\n",grn,nrm,before?"on":"off",after?"on":"off"); }
  before=MOB_FLAGGED(original,MOB_AGGRESSIVE)!=0; after=MOB_FLAGGED(preview,MOB_AGGRESSIVE)!=0;
  if (before!=after || after) { if (before!=after) changes++; write_to_output(d,"  %sMOB aggressive%s              %s -> %s\r\n",grn,nrm,before?"on":"off",after?"on":"off"); }
  if (!changes) write_to_output(d,"  No field values change.\r\n");
  free(preview);
  OLC(d)->monster_preset_pending=id; OLC_MODE(d)=MEDIT_MONSTER_PRESET_CONFIRM;
  write_to_output(d,"%sApply this preset?%s (Y/N): ",yel,nrm);
}

static void medit_monster_preset_menu(struct descriptor_data *d)
{
  int i; get_char_colors(d->character); clear_screen(d);
  write_to_output(d,"%s--- Monster Presets ---%s\r\n",cyn,nrm);
  for (i=0;i<NUM_MONSTER_PRESETS;i++) write_to_output(d,"%s%2d%s) %-22s%s",grn,i+1,nrm,monster_presets[i].name,i%2 ? "\r\n" : "  ");
  write_to_output(d,"\r\n%sCurrent:%s %s%s%s\r\n",cyn,nrm,yel,
    OLC_MOB(d)->monster_preset.id>=1 && OLC_MOB(d)->monster_preset.id<=NUM_MONSTER_PRESETS ? monster_presets[OLC_MOB(d)->monster_preset.id-1].name : "None",nrm);
  write_to_output(d,"Applying a preset replaces the supported preset fields; other abilities remain.\r\nApply a number; %shelp <number>%s shows traits and source. %sclear%s restores preset changes; later edits are kept. %sQ%s returns.\r\nChoice: ",grn,nrm,grn,nrm,grn,nrm);
  OLC_MODE(d)=MEDIT_MONSTER_PRESET;
}
