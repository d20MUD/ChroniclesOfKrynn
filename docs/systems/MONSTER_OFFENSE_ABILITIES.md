# Monster offense abilities

In medit, open **Monster Abilities**, then **Offense and Combat Attacks**.
Select an ability by number, enter a field and value, and save the mob when
leaving medit. A zero chance disables Attach or Bleed; zero dice disables
Blood Drain. The list's `delete <number>` command clears an ability's settings.

* **Attach** (2): Set `chance 0-100`. A successful melee hit can latch the mob
  onto its target. Both can act, but neither can flee or walk away until the
  hold is broken or released. The target can use `struggle` or `grapple` to
  escape or reverse the hold. Forced separation also ends the attachment. This applies to all the
  mob's melee attacks; selecting an individual attack is not yet supported.
* **Bleed** (3): Set `chance 0-100` and `dice 1-100` (the die size). A hit
  causes recurring physical bleed damage once every six seconds. Monster
  bleeds do not stack; the strongest average damage remains. Magical healing
  or a DC 15 Heal check through `treatinjury` stops it.
* **Blood Drain** (4): Set `dice 0-100` (the die size). While the mob holds
  a living, non-ooze, non-elemental target in a grapple or attachment, it
  deals 1 die of the configured size in Constitution damage each six-second round.
  Constitution damage heals naturally using the ability damage recovery rules.
  Constitution cannot fall below 1. A mob needs a way to grapple or Attach
  separately; Blood Drain does not itself initiate a grapple.

* **Blood Rage** (5): Set `enabled 1`. Damage queues a rage on the next
  combat round. It grants +2 Strength and Constitution and -2 AC until combat
  ends or roughly one minute elapses. Set `enabled 0` to disable it.
* **Breath Weapon** (6): Set `type 1-5`, `chance 0-100` and `recharge 1-100`
  rounds. Types are fire, cold, electricity, acid and poison gas, respectively;
  `type 0` disables the ability. The mob's AI may use the existing room-wide
  NPC breath attack when ready and able to take a standard action. It does not
  use breath while AI is disabled, incapacitated, or casting. The attack targets its current enemy and that enemy's group; unrelated
  characters are excluded by the targeting rules. The existing breath spells
  determine damage and saves, scaling damage with mob level; they do not model
  separate cone or line geometry.
* **Burn** (7): Set `dice 0-100` to the size of a single fire-damage die and
  `dc 1-100` for the Reflex save. Zero dice disables the ability. Melee hits
  deal that extra fire damage; on a failed save, the victim takes the same die
  of fire damage for 1d4 rounds. Unarmed and natural hits against the monster
  also trigger Burn. `rollfire` uses a full-round action to attempt another
  Reflex save with a +4 bonus to extinguish the monster's flames.

Monster area attacks that use the shared spell targeting rules should wrap their
spell call with `monster_area_begin()` and `monster_area_end()` from
`monster_area.h`. This captures the target and party members in the room when
the attack begins, including NPC party members, and retains the normal area
attack protections. End the context even if the caster is extracted, passing
NULL in that case. Each context applies to its specified spell only.

* **Constrict** (8): Set `dice 0-100` to the size of one bludgeoning
  damage die. A successful grapple, reversal or pin check deals that damage.
  Configured mobs attempt grapples or pins as combat AI actions.
* **Curse** (9): Set `chance 0-100` and the Will save `dc 1-100`. A hit
  can impose -2 on attack rolls, damage rolls and Will saves until remove
  curse is used. Zero chance disables it.

* **Disease** (10): Set `type 1-13`, `chance 0-100`, and `dc 1-100`.
  Types 1-7 are blinding sickness, cackle fever, filth fever, mindfire,
  red ache, shakes, and slimy doom. Types 8-13 are bubonic plague, demon
  fever, devil chills, leprosy, mummy rot, and dementia dust. Selecting a
  type sets its standard Fortitude DC; builders may override it. All listed
  diseases use injury transmission through a monster's successful hit.

  Disease normally requires two consecutive periodic saves to recover;
  devil chills requires three. Leprosy has a 2d4-week onset and weekly saves
  at 8 above its infection DC. Mummy rot has a one-minute onset, cannot be
  cured naturally, and requires remove curse followed by remove disease
  within one real minute. It blocks natural healing and can disrupt
  conjuration healing. Death from mummy rot has no special corpse or
  resurrection consequences. Dementia dust uses the mental disease track: weekly
  failed saves worsen its symptoms, and remove disease stops the disease
  without removing symptoms. Heal or restoration removes those symptoms.
  Symptoms include shaken, reduced spell DCs and access to high circles,
  loss of mental-stat bonuses to daily abilities and bonus spell slots,
  unreliable actions, distorted perceptions, and finally a coma. The
  coma prompts a Fortitude save on reaching that stage and every three
  in-game hours thereafter. Failure causes 30 real seconds of sleep;
  checks and entry into the coma stage are deferred during combat. This
  game has no separate greater restoration spell.

  Disease-caused ability damage does not heal naturally while the relevant
  infection is active; curing the disease does not remove that damage. The
  disease and countdown are saved on the player and advance while active.
  Existing ability damage rules limit scores to a minimum of one.

* **Distraction** (11): Set a Fortitude `dc` from 1-100; 0 disables it.
  Damage to a living target can nauseate it for one round on a failed save.
  The target can move but cannot attack or use standard or swift actions.
* **Energy Drain** (12): Set `levels 1-20` and a Fortitude `dc 1-100`.
  Each successful physical hit inflicts that many negative levels without an
  initial save; a critical hit doubles them. Each level applies -5 maximum
  and current hit points and the native level-drain penalties. After 24 real
  hours each level separately allows a Fortitude save, becoming permanent on
  failure. Restoration removes the levels. Death ward and nonliving creatures
  are immune. The monster receives 5 temporary hit points per level for one
  real hour.
* **Engulf** (13): Set `chance`, Reflex `dc`, and acid `die` size. A monster
  can spend a full round engulfing its target and their party in the room.
  Failed saves pin and trap victims, who take 1dN acid damage each round,
  risk suffocation, and may use `struggle` to escape. Use `engulfchoice attack`
  to take an attack of opportunity instead of the Reflex save, or
  `engulfchoice dodge` to choose the save. The choice lasts for the session.
  If no attack of opportunity is available, the victim receives the save.
* **Entrap** (14): Set `chance`, Fortitude `dc`, and `duration` in real
  minutes. Failed saves entangle; a second failure makes the target helpless.
  `struggle` spends a full round on a Strength check to escape. Free movement
  releases the binding. Set binding `hp 1-1000` and `hardness 0-100`; an
  unconfigured binding has 10 hit points and no hardness. Use `attackbinding
  <target>` or `attackbinding self` to attack it. A helpless victim can cast
  supported verbal-only spells and innate abilities with a DC 20 concentration
  check.
* **Fast Swallow** (15): Set `chance`; requires Swallow Whole. The monster
  can try to swallow an opponent immediately after it gains a hold on a hit.
* **Swallow Whole** (35): Set `chance` and acid `die` size. The monster can
  attempt to swallow a smaller held opponent. The victim takes 1dN acid damage
  per round and may `struggle` back into the creature's grasp, or cut free
  with a light slashing or piercing weapon. A cutting escape prevents another
  swallow until the monster heals the wound. Swallowed victims travel with the
  captor when it changes rooms.
* **Fear** (16) and **Fear Cone and Ray** (17): Set type, chance, Will DC,
  duration and recharge. Fear uses an aura as a free action; the second ability
  uses a standard action for a cone or a single-target ray. Auras and cones affect only the combat target
  and their party in the room. Fear and mind-affecting immunity apply.

* **Gaze** (18): Set `chance 0-100`, Will save `dc 1-100`, and `duration
  1-100` rounds. While fighting, the monster can frighten its current enemy
  if that enemy is awake and can see it. Fear and mind-affecting immunity
  apply. Zero chance disables the gaze; the supported effect is fear.
* **Grab** (19): Set `chance 0-100`. A successful melee hit can make a free
  grapple maneuver without provoking an attack of opportunity. Normal grapple
  protections apply. Constrict and Fast Swallow can follow a successful grab.
* **Heat** (20): Set `die 0-100`. Melee hits deal 1dN additional fire damage;
  unarmed and natural melee hits against the monster also trigger it. Zero
  disables Heat. This damage uses the normal fire resistance and immunity rules.
* **Multiweapon Mastery** (21): Set `enabled 1` to remove the existing
  dual-wield attack penalty for this monster; `enabled 0` disables it. The
  combat system currently supports a primary and an off-hand weapon.

* **Natural Attacks** (22): Set `bite`, `claw`, and `gore` to 0–4 each.
  An unarmed monster uses that attack routine instead of its normal weapon
  routine. Damage scales with size and follows the existing natural attack
  rules; a single available attack action uses the first configured attack.
  Equipped weapons take precedence. Set all three to zero to disable it.
* **Paralysis** (23): Set `chance 0-100`, Fortitude save `dc 1-100`,
  `duration 1-100` rounds, and `recharge 1-100` rounds. Melee hits can trigger
  paralysis; triggering starts recharge even when the save succeeds. The
  recharge belongs to the monster and applies across all targets. Paralysis
  immunity and freedom of movement prevent the effect. The default recharge
  is five rounds; zero chance disables it.

* **Poison** (24): Select `type 1-28` from the displayed list, then set
  `delivery 1` for contact or `delivery 2` for injury, `chance 0-100`,
  `save 0-4`, and `dc 1-100`. Save types are Fortitude, Reflex, Will, poison,
  and death, respectively. Injury applies on successful melee hits. Contact
  applies on the monster's unarmed and natural hits, and when an opponent hits
  the monster unarmed or naturally. Weapons and ranged attacks do not make
  skin contact. Poison immunity and poison-specific saving throw bonuses
  apply. Remove Poison, Panacea, poison mercy and poison treatment remove the
  poison. Existing types use the game's poison affect durations and
  penalties; their separate spell damage packet is not applied. the new greenblood oil, nitharit and black lotus extract profiles
  apply immediate temporary Constitution penalties of 1, 1d3 and 1d6,
  respectively, for 10 rounds. They do not model the source rules' onset,
  repeated saves, or stacking. Set `type 0` or `chance 0` to disable exposure.

* **Pounce** (25): Set `enabled 1` to make the monster use its full attack
  routine when it charges. Set `enabled 0` to disable it. Aggressive monsters
  with Pounce can charge when initiating combat; charge uses a full-round action.
* **Powerful Blows** (26): Set `bonus 0-100` to add that flat damage bonus to
  each natural attack. Zero disables it; weapon attacks do not receive it.
* **Powerful Charge** (27): Set `die 0-100` to add 1dN damage to the first
  attempted melee attack of a charge if it hits. A miss consumes the bonus;
  with Pounce, later attacks do not receive it. Aggressive monsters with this
  ability can charge when initiating combat. Zero disables the bonus.

  Monsters with Pounce or Powerful Charge also consider charging remembered
  enemies and enemies they engage while helping allies. In combat, they can
  charge an out-of-reach enemy if they can close the gap within twice their
  speed. Charging requires both standard and move actions, and is unavailable
  while the monster is incapacitated, restrained, casting, or AI-disabled.

* **Pull** (28) and **Push** (29): Set `chance 0-100` and `feet 1-100`.
  A melee hit can attempt a forced-movement maneuver. Success changes the
  distance between the combatants within the room, capped by the room size.
  Freedom of movement, grounded targets, grapples, and containment prevent it.
  If both abilities are configured, Push is attempted when Pull does not move
  the target. Zero chance disables either ability.
* **Rake** (30): Set `attacks 0-4` and `die 0-100`. The monster makes that
  many additional secondary claw attacks while it holds a grapple, or after
  pouncing. Each claw uses 1dN damage when a die is configured; die 0 uses
  the existing size-based claw damage. Strength and Powerful Blows apply as
  normal. Rake can trigger once per six seconds. Zero attacks disables it.
* **Rend** (31): Set `die 0-100`. Two successful natural claw attacks against
  the same opponent within six seconds deal 1dN additional slashing damage.
  Rend triggers at most once per six seconds; rake claws can contribute.
  Zero disables it.

  A mob configured with Rake can choose to initiate a grapple in combat. Pull
  and Push are automatic follow-ups to qualifying melee hits; they do not
  require the mob to choose a separate AI action.

* **Rock Throwing** (32): Set `chance 0-100`, `die 1-100`, and `recharge
  1-100` rounds. The monster can spend a standard action to throw a rock at
  its current enemy within 60 feet, using a ranged attack roll; a hit deals
  1dN bludgeoning damage. This does not consume an inventory object.
* **Trample** (36): Set `chance 0-100`, `die 1-100`, Reflex save `dc 1-100`,
  and `recharge 1-100` rounds. As a full-round action, the monster damages
  smaller members of its target's party in the room for 1dN plus 1.5 times
  its Strength bonus; a successful Reflex save halves the damage. The game
  does not model a movement path or an attack-of-opportunity choice for this
  ability.
* **Smother** (33) and **Strangle** (34): Set `chance 0-100`. The mob can
  initiate a grapple and spend a standard action to start a choking hold.
  Living targets that need air use the same suffocation progression as Engulf;
  escaping the grapple or freedom of movement ends the hold. Strangle also
  inflicts 1dN bludgeoning damage per effect tick, configured with `die`.
* **Trip** (37): Set `chance 0-100`. A successful melee hit can trigger a free
  trip attempt using the ordinary combat maneuver and protection rules.
* **Web** (39): Set `chance`, Reflex `dc`, `die` (duration in effect ticks),
  and `recharge` in rounds. The monster spends a standard action to shoot a
  web up to 60 feet. The resulting web uses the regular spell effect and its
  removal and freedom-of-movement interactions.
* **Whirlwind** (40): Set `chance`, `die`, Reflex `dc`, and `recharge`. The
  monster becomes a flying vortex for three effect ticks and can spend a
  standard action each round to batter its enemy and that enemy's party in
  the room for 1dN bludgeoning damage (Reflex halves). It uses normal movement;
  the vortex does not pick up or carry creatures.

### Defenses, DR and Healing

The monster ability editor's second category configures the following defenses:

* **Amorphous**: Immune to critical hits and precision damage, including sneak
  attacks, duelist precise strikes, and bard precision bonuses.
* **Apocalyptic Resurrection**: Set a valid domain room vnum. On death the
  monster leaves its equipment, carried items and gold, then reforms in that
  room at full health. The same mob vnum can resurrect once per in-game year.
  A cooldown file under `lib/etc` survives server restarts; if it cannot be
  safely recorded, the creature dies normally. Player-owned mobs cannot use it.
  The revived creature avoids initiating aggressive attacks during cooldown.
* **Channel Resistance**: A bonus on saving throws against damaging positive
  and negative channel energy. It does not alter ordinary spells or healing.
* **Damage Reduction**: Set an amount and one bypass from the displayed menu.
  It competes with the existing typed DR sources and is applied to physical
  weapon and natural attacks. Existing legacy flat DR remains in effect.
* **Fast Healing**: The configured number of hit points is recovered each
  combat round while alive, up to maximum HP, including during combat.
* **Ferocity**: The monster remains conscious and staggered at zero or negative
  HP. It loses one HP per combat round below zero and dies at negative
  Constitution. Healing above zero removes the ferocity stagger.
* **Fortification**: Set the percentage chance to negate critical hits and
  precision attacks. Expose Weakness causes two checks, both of which must
  block the attack.
* **Immunity**: Toggle individual immunities to fire, cold, acid, electricity,
  sonic, poison, disease, paralysis and sleep. Damage immunity is applied in
  the damage pipeline; disease, poison, paralysis and sleep also use their
  existing immunity checks.
* **Incorporeal**: Nonmagical attacks from corporeal attackers do no damage;
  magic weapons and spells deal half damage. Force, channeled energy, ghost
  touch and incorporeal attackers deal full damage. Existing incorporeal
  interaction rules also apply.
* **Light Blindness**: On exposure to sunlight or a daylight room effect, the
  monster is blinded for one round. Continued exposure imposes -1 on attacks,
  weapon damage, saves and skill checks. Darkness resets the exposure trigger.
* **Light Sensitivity**: While exposed to daylight or a daylight room effect,
  the creature takes the existing dazzled attack penalty.
* **Natural Invisibility**: The monster remains invisible while attacking;
  see invisibility, true sight and blindsight use the normal visibility rules.
* **Negative Energy Affinity**: Negative damage heals the monster. Cure wounds,
  heal and positive channel energy harm it; negative channel energy heals it.
* **Poisonous Blood**: Choose an existing poison, chance, save and DC. A
  confirmed critical hit with a piercing or slashing melee weapon within five
  feet sprays the attacker; reach weapons are excluded. Poison resistance,
  immunity, saves and cures use the existing poison system.
* **Psychic Resilience**: The monster receives +4 on saves against psionic
  powers, the game's existing representation of psychic magic.
* **Regeneration**: Configure HP per round and a bitmask of bypass energies:
  fire 1, acid 2, cold 4, electricity 8 and sonic 16 (add values to combine).
  While active, lethal HP damage leaves the monster unconscious until it
  heals. A successful bypass-energy attack suppresses regeneration for the
  following combat round, allowing death normally during suppression. Death
  effects and other ways to die outside the hit-point damage pipeline retain
  their existing behavior.
* **Resistance** and **Vulnerabilities**: Configure fire, cold, acid,
  electricity and sonic as percentages, using the existing resistance system.
  An energy type can have one signed value: setting its vulnerability replaces
  its resistance and vice versa.
* **Rock Catching**: A Large or larger monster that can see an incoming monster
  rock throw can attempt a Reflex save once per round. The DC is 15, 20 or 25
  based on the rock thrower's size. Successful catches negate the damage.
* **Spell Resistance**: Set a resistance value; it competes with the existing
  spell-resistance sources and uses their caster checks and exemptions.
* **Split**: Configure a minimum remaining HP and a bitmask of triggering
  damage: slashing 1, piercing 2, electricity 4. After qualifying damage the
  monster splits into two, each with half the remaining HP. Spawned copies
  grant no experience or generated treasure and do not run death triggers or
  satisfy kill quests. Owned, scripted-special and hunt mobs cannot split.
* **Sunlight Powerlessness**: In direct natural sunlight the monster is
  staggered and cannot make weapon attacks or deal hostile damage. A daylight
  spell alone does not trigger it.
* **Water Dependency**: The monster can remain out of water for one minute per
  Constitution point, then begins suffocating. Returning to a water sector
  resets the timer and the suffocation progression.

### Senses, Auras and Magic

* **All-Around Vision** prevents flanking and adds 4 to Perception checks.
* **Blindsense** and **Blindsight** use configurable combat-distance ranges in
  the same room. Blindsense locates targets while they retain concealment;
  blindsight also ignores visual concealment within range.
* **Darkvision** enables the existing room-wide darkvision behavior. **Dragon
  Senses** combines that behavior with 60-foot blindsense; the game does not
  model the tabletop's separate normal-light and dim-light sight distances.
* **Emotion Aura** requires living casters within 30 feet to pass the
  configured concentration DC when casting psionic powers or fear spells.
  The game does not currently model emotion components or target-side checks
  for area spells.
* **Expanding Blindsense** configures an echosense range using blindsense rules;
  deafness disables that additional sense. The other optional sensory variants
  are not modeled.
