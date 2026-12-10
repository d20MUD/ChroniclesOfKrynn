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
