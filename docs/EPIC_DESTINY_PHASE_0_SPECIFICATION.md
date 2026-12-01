# Epic Destiny Phase 0 Specification

Status: phase 0 design baseline, version 1. This defines later implementation work; it does not enable gameplay or migrate players. Numerical values are initial balance values, subject to the phase 8 measurements. Changes must update this specification and help together.

This specification supersedes conflicting tentative decisions in the [outline](EPIC_DESTINY_PROGRESSION_OUTLINE.md) and [implementation plan](EPIC_DESTINY_IMPLEMENTATION_PLAN.md). Phase 0 completion means the rules and implementation contracts are specified, not that balance has been measured on a running game.

## 1. Decisions

| Decision | Version 1 rule |
|---|---|
| Entry | Mortal player, character level 30, one selected destiny, starts at destiny level 0. No banked pre-enrollment XP or automatic class advancement. |
| Bonus epic feats | All paths gain one general epic feat point at destiny levels 2, 4, 6, 8 and 10, in addition to each level's destiny ability. Spend through study with native prerequisites; respec refunds cleared selections. |
| Persistence | Progress/choices and bonus-feat spending remain in pfiles; timers, daily/activity tracking and durable award recovery use MySQL. |
| First milestone | Level 1 requires 7,000 destiny XP. Level 0 grants only a title/progress display; no transformation or weaknesses. |
| Identity | New entrants retain base race. Legacy lich/vampire PCs become campaign-appropriate human: `DL_RACE_HUMAN` under Dragonlance, otherwise `RACE_HUMAN`. Never renumber the legacy race constants or change NPC prototypes. |
| Alignment | Lich enrollment requires evil; other destinies accept any alignment, subject to existing deity restrictions on Divine Exemplar. Alignment changes never remove earned levels, transformation, weaknesses, or basic defenses. A non-evil lich retains powers; its ritual was an evil act, not a permanent alignment lock. Vampire feeding retains existing good-alignment restrictions. |
| Classes | No hard class restriction on any destiny. Branch choices have the explicit prerequisites below. No automatic class features or spell lists. |
| Selection | One active destiny. Independent destiny respec allows switching paths after in-game confirmation and durable validation; it clears destiny branch choices. |
| Ordinary progression | No class respec, ordinary XP reset, forced alignment change, or replay of old racial transformation quests. Death never removes destiny XP. |
| Daily earning | Per character: global 1,000 XP/day; each enabled category 250 XP/day; reset at 00:00 UTC. No rollover or multiplier. |
| Legacy head start | Matching destiny, exactly 42,000 cumulative XP (level 3), once. Leaves 343,000 XP / 343 fully capped days to level 10. This is an intentional exception to normal daily earning caps. |
| Legacy below level 30 | Apply the same conversion/head start and activate earned benefits, including below 30. Record a legacy exception; earning stays disabled until 30. Do not strip the character's transformation while it levels back up. |
| Level loss | Active benefits remain after later ordinary level loss; earning requires level 30. Use effective character level `C = min(30, actual level)` in formulas. Legacy exceptions do not increase C. |
| Respec | Character respec preserves destiny, choices, XP, daily usage and cooldowns. Independent destiny respec may switch paths and clears destiny choices and tracked destiny-funded feat ranks, refunding those points. Independent destiny respec removes half of destiny XP (remaining XP rounded down), recalculates level, and requires an explicit confirmation code. Preserve daily usage and cooldowns; never refill resources. Revalidate branch prerequisites after character respec. |
| New functionality ceiling | Extend existing effects and combat hooks; no extra action slot, follower capacity, freely transferable destiny item, off-screen resurrection, or unrestricted spell-copy system. |

The requested level 3 migration leaves later legacy abilities locked until earned. It is not a promise of equivalent old combat power; the comparison in section 7 describes the former level 9 proposal and requires review for level 3.

## 2. Shared milestone contracts

### Notation, actions, and resolution

- `D` is earned destiny level, 0–10. `C` is character level capped at 30. `M` is the greatest permanent, unbuffed STR/DEX/CON/INT/WIS/CHA modifier, with a minimum of 0, snapshotted at activation. Use the character's legal base/derived permanent scores after racial/destiny adjustment, never a temporary buff.
- `DC = 10 + floor(C/2) + M`. Every explicitly specified destiny save uses this DC through a new explicit-DC adapter to existing save resolution. A local variable called `dc` in legacy code does not establish this behavior. Do not double-add caster stats.
- One round is six real seconds. All seconds below are real seconds. Do not copy legacy affect duration integers as seconds; adapt through the actual affect scheduler.
- `P`: passive, no action/resource/cooldown, permanent while eligible. Target self; no save or damage unless stated.
- `S/c/d`: standard action, cooldown `c` seconds, effect lasts `d` seconds. Cost is the standard action and cooldown only, with no mana/PSP/move/gold/item cost unless explicitly stated. A direct strike/heal has duration 0. `W/c/d` uses a swift action instead. `R/c`: automatic reaction with cooldown c and no action.
- Every row uses its own ability ID/cooldown unless it upgrades a named earlier ability. An upgrade replaces listed numbers rather than adding a second activation. Cooldown reductions affect future uses, not a timer already spent.
- Active buffs/heals target self unless a row permits one same-room visible grouped ally or a group. A group effect targets source plus at most five other living, same-room grouped player characters, selected by stable player ID; it never benefits additional NPC followers. Revalidate recipients at activation.
- Enemy powers require visible same-room legal hostile targets, normal formation/reach rules, nonpeaceful room, PvP permission, and native target protections. No blind or remote attacks. Target checks occur before cost commitment. A valid miss, save, immunity, or resisted effect consumes the action and cooldown; invalid targeting does not.
- Weapon strikes perform one normal manual weapon/unarmed attack using native hit, critical, immunity, and damage handling. They do not start an extra attack chain or bypass normal action cost. A stated flat bonus is added once to that strike, not each offhand/projectile/proc; it is not multiplied by criticals. Preserve the selected attack's physical damage type and DR.
- Spell/power bonuses apply only to manually initiated ordinary class spells/powers, including the native warlock blast when specified. No item casts, summon attacks, retaliation, destiny powers, or proc recursion. Each target's normal damage/healing packet receives the stated percentage once; no double bonus on damage-over-time refresh. Healing bonuses apply to legal restoration, including legal negative-energy healing of undead, not to harmful effects.
- An explicit damage percentage modifies pre-mitigation damage, rounded down. It does not ignore saves, resistance, immunity, or DR. An explicit heal uses the normal healing pipeline, capped at missing HP and subject to healing restrictions. No destiny heal overheals except an explicitly capped temporary-HP effect.
- Mental, fear, charm, blindness, paralysis, and movement effects respect their corresponding native immunities. A control immunity does not remove an independent damage component. New generic damage powers are subject to spell resistance, using a d20 plus character level capped at 30 against the target's native SR; they do not receive ordinary-cast penetration bonuses. Weapon strikes and native blood feeding use their native resistance rules.

### Stacking and persistence profiles

Each milestone inherits these rules, so the tables need not repeat them 100 times.

- `P` values are source-tagged and derived on demand. They never mutate saved base stats, feat purchase counts, class levels, or skill ranks. Tier upgrades replace the previous tier.
- AC uses its stated existing type: insight, dodge, natural armor, or deflection. Skills use competence; saves use resistance unless explicitly insight. Same typed source does not stack with itself; apply existing type rules against other effects. Untyped destiny attack/damage/HP/penetration increases stack with ordinary class/gear effects once. Stat increases below are a single destiny racial-adjustment source and replace legacy racial adjustment, never double it.
- Destiny flat physical DR is a candidate layer, not an addition to every existing DR layer. Preserve the existing non-destiny reduction calculation as one existing candidate, then select the stronger applicable result after bypass conditions; an active larger destiny DR replaces its smaller passive value. Energy resistance uses the strongest applicable resistance of that type; immunity remains immunity. SR is a floor (`max(existing SR, destiny SR)`), never an additive SR bonus.
- Percentage damage/heal buffs within a destiny use the highest applicable percentage, not their product or sum. Other existing systems retain their documented behavior; add the destiny percentage once at the native enhancement boundary. Spell DC/penetration increments from distinct rows add once unless a row says total.
- Temporary HP uses one destiny pool per recipient: replace only with a greater remaining pool, never add or heal. Duration expiry discards it. Other systems' temporary HP retain their own rules; a damage packet is absorbed once by each legal layer, not repeatedly by copied hooks.
- Persistent: selection, XP, choices, migration provenance, daily ledger, cooldown absolute expirations. Passive eligibility is rebuilt. Temporary buffs, debuffs, pools, armed reactions, and summoned lifetime use absolute expiry; logout/death cancels destiny-created temporary effects and summons without refund. Restart cancels those temporary effects instead of replaying activations; cooldowns still run offline. Stable undead identity and feeding history persist.
- Native wolf/bat forms use the existing form lifecycle; cancel and safely restore on logout/death rather than retaining a second transformation. Retain existing unrelated class forms and their eligibility.
- Survival triggers use the native lethal-hit boundary after earlier avoidance/prevention. Once a survival effect succeeds, end processing of that lethal packet. Do not spend another survival cooldown for the same hit. No interception of scripted death/extraction or self-inflicted/environmental damage. No revival of an already dead character or restoration of casting resources.
- All special abilities are disabled for NPC destiny state. Native NPC racial and subrace abilities retain their existing behavior. Only the new player adapters use the numbers in this specification.

### Implementation classification

`U` means a verified native mechanic can be reused with its eligibility adapter; `E` means extending a verified primitive with new parameters/source/lifecycle integration; `N` means a bounded new hook or state machine. None means existing behavior is already correct for the proposed ability. Matrix keys in section 6 identify evidence and integration limits.

## 3. The 100 milestones

A required branch is selected when its milestone is reached. Until chosen, only that branch benefit is inactive; XP and other unlocked rewards remain. All choices listed here are exhaustive for version 1.

### 3.1 Lich — IDs L01–L10

| ID / level | Exact benefit | Activation / classification |
|---|---|---|
| L01 / 1 | Undead identity and native undead healing/targeting interactions; ultravision; +2 CON/DEX/WIS and +6 INT/CHA; +10 plus 4*C maximum HP; +8 competence Perception/Sense Motive/Stealth; Acrobatics counts as a class skill. No change to purchased ranks. | P; E: IDENTITY, STAT, SKILL. |
| L02 / 2 | Lich Touch: `10 + M + C d4` negative damage; Fortitude DC negates paralysis for 12s, not damage. On self or a grouped undead ally, instead heal twice the rolled amount with no paralysis. Also grant native improved unarmed proficiency and unarmed damage floor 2d4, with +floor(C/2) damage; do not replace a stronger class unarmed die. | S/60/0; E: TOUCH, ATTACK. |
| L03 / 3 | DR 4/— and +5 natural armor. | P; E: DR, AC. |
| L04 / 4 | Aura of Dread: native hostile room-area selection, Will DC negates fear; fear lasts 12s and attempts one native flee. | S/120/12; E: FEAR. |
| L05 / 5 | SR floor C+15. Touch gains +20 damage before undead healing multiplication. | P; E: SR, TOUCH. |
| L06 / 6 | Rejuvenation intercepts one eligible lethal hit; set HP to 50% maximum (minimum 1), negate that hit. No move/PSP/slot restore. | R/600; E: SURVIVAL. |
| L07 / 7 | Choose Grave Scholar: +2 DC and +2 penetration on ordinary Necromancy spells/powers; requires access to at least one such class spell/power. Or Death's Hand: Touch +40 damage (in addition to L05), cooldown 45s. No-caster default is Death's Hand. | P; E: CAST, TOUCH. |
| L08 / 8 | DR becomes 8/—; cold and electricity immunity through native immunity handling. | P; E: DR, RESIST. |
| L09 / 9 | Dread duration becomes 18s and cooldown 90s; also +2 resistance to all saves. | P upgrade; E: FEAR, SAVE. |
| L10 / 10 | Phylactery of the Undying: Rejuvenation now restores full HP and has a 300s cooldown; native phylactery messaging. No item dependency, remote respawn, new life counter, or restored resources. | Upgrade R/300; E: SURVIVAL. |

### 3.2 Vampire — IDs V01–V10

All vampire active powers require `CAN_USE_VAMPIRE_ABILITY` and retain native good-character feeding legality. Covering sunlight damage with a cloak does not automatically permit abilities. New feeding interactions additionally validate PvP and protected targets; native helper checks alone are insufficient.

| ID / level | Exact benefit | Activation / classification |
|---|---|---|
| V01 / 1 | Undead identity; +6 STR, +4 CON/DEX/CHA, +2 INT/WIS; +10 plus 4*C max HP; +8 competence Bluff/Perception/Sense Motive/Stealth; native feeding clock/modifiers and noncombat feeding permissions. Native weakness tick: uncovered sunlight 2d6 damage, running water floor(max HP/3), retaining native recently-died/respec exemptions. | P; E: IDENTITY, STAT, FEED. |
| V02 / 2 | Blood Drain lasts 60s, ticks at most once/6s while fighting the same legal living non-ooze/non-elemental target. Each tick: 5 blood-drain damage, 5 HP restoration, Fortitude DC or 1d4 CON damage for 300s. CON damage cannot lower effective CON below 1. Native feeding clock reduction 25/tick, floored at zero. No overheal. Stops on target change, separation, death, or invalid feeding. | S/60/60; E: BLOOD. |
| V03 / 3 | +6 natural armor, DR 10 bypassed only by attacks satisfying native magic-and-silver flags, cold/electricity resistance 10; fast healing 5 HP/6s only outside sunlight/running water. No additional combat tick bonus. V03/V10 natural armor, DR and energy resistance are suppressed in sunlight/running water; no level-based removal of weaknesses. | P; E: AC, DR, RESIST, REGEN. |
| V04 / 4 | Existing wolf/bat forms, native form statistics and equipment/casting restrictions; no stacked forms. Standard action to change or return; no cooldown; indefinite until return or forced removal. +30 competence Climb. | S/0/per form; U/E: FORM, SKILL. |
| V05 / 5 | Children of the Night: invoke existing C_O_T_N summon selection at C, with one native summon group under existing follower limits; lifetime 180s. No stat bonuses beyond native summon template. | S/300/180; E: SUMMON. |
| V06 / 6 | Dominate one visible sentient living NPC that can meet the gaze: native charm/follower checks plus Will DC; 60s duration. No control of player characters or protected NPCs. | S/120/60; E: CHARM. |
| V07 / 7 | Slam retains native attack/maneuver outcome; a successful legal slam also attempts Will DC or one native negative level for 60s. This destiny source caps at one negative level per target; subsequent applications refresh duration rather than adding levels. Drain component cooldown 60s, spent on a qualifying slam attempt even if target saves; native slam action restrictions still apply. Blood Drain damage/healing become 10/tick, still no overheal. | Native slam action + drain recovery 60s; E: DRAIN, BLOOD. |
| V08 / 8 | Gaseous Form grants native immaterial/levitate flags and restrictions for 60s; standard action, cooldown 120s; can dismiss without an action. Fast healing becomes 8 HP/6s under V03 restrictions. | S/120/60 + P; E: FORM, REGEN. |
| V09 / 9 | Create one native vampire spawn from an eligible drain-marked NPC corpse, consuming it. Native spawn template at C, existing owner/follower limits, 600s lifetime; no player corpses. Also grant effective Alertness, Combat Reflexes, Dodge, Improved Initiative, Lightning Reflexes, Toughness if absent. Duplicate ownership gives no extra ranks or replacement feat. | S/300/600 + P; E: SUMMON, FEAT. |
| V10 / 10 | Natural armor becomes +8, DR becomes 15 with same bypass, energy resistance becomes 20. Choose Blood Drain, Domination, or Children of the Night: reduce its listed cooldown by 50%, rounded up. One choice only. | P; E: AC, DR, RESIST, TIMER. |

### 3.3 Eternal Champion — IDs C01–C10

| ID / level | Exact benefit | Activation / classification |
|---|---|---|
| C01 / 1 | Discipline: Assault +2 attack/+4 physical weapon/unarmed damage; Bastion +2 insight AC/DR 3/—; Pursuit +2 dodge AC and reduce native movement-point walk cost 20%, rounded up, minimum 1. | P; E: ATTACK, AC, DR, MOVE. |
| C02 / 2 | +120 maximum HP. | P; E: STAT. |
| C03 / 3 | Signature Strike: one native manual strike, +40 physical damage on hit. | S/30/0; E: ATTACK. |
| C04 / 4 | +10 competence Acrobatics and +4 insight defense against native trip/grapple maneuver checks. | P; E: SKILL, MANEUVER. |
| C05 / 5 | +4 resistance to saves against fear, paralysis, and stun, identified by native effect context; no new save for effects without one. | P; E: SAVE. |
| C06 / 6 | Discipline totals become Assault +4 attack/+8 damage; Bastion +4 insight AC/DR 6/—; Pursuit +4 dodge AC and 40% walk-cost reduction. | P; E: C01 keys. |
| C07 / 7 | All manual weapon/unarmed damage +8, once per native attack, no extra attack slot. | P; E: ATTACK. |
| C08 / 8 | Last Stand: DR 15/— and +4 resistance all saves for 18s. | W/180/18; E: DR, SAVE. |
| C09 / 9 | Signature Strike bonus becomes +80; on hit, Fortitude DC or target takes −2 attack for 12s. Save failure does not multiply damage. | Upgrade S/30/0; E: ATTACK, DEBUFF. |
| C10 / 10 | Legend Never Falls: one eligible lethal hit leaves HP at 25% maximum (minimum 1) and negates the hit. | R/900; E: SURVIVAL. |

### 3.4 Divine Exemplar — IDs D01–D10

Deity is a stored existing deity choice; nonreligious characters must choose one on enrollment. Native deity alignment rules govern new divine activations; existing permanent defenses remain on deity mismatch, but activations pause until reconciled. No automatic conversion or XP loss.

| ID / level | Exact benefit | Activation / classification |
|---|---|---|
| D01 / 1 | Calling: Protection +2 deflection AC; Restoration +10% ordinary class healing; Judgment +2 attack/+4 weapon damage. Restoration also enhances D03/D08 fixed heals by 10% as an explicit exception to the ordinary-cast rule. | P; E: AC, HEAL, ATTACK. |
| D02 / 2 | +2 resistance all saves. | P; E: SAVE. |
| D03 / 3 | Invocation, self or one grouped ally for friendly variants: Protection gives 100 temporary HP for 30s; Restoration heals 120; Judgment deals 60 holy/unholy damage to one enemy (holy for good deity, unholy for evil, choose permanently per neutral deity, retained across respecs away and back), Will DC half. | S/60/30 or 0; E: TEMP, HEAL, DAMAGE. |
| D04 / 4 | Choose Arms: +2 attack/+6 weapon damage; or Mysteries: +2 spell/power penetration and +10% ordinary spell/power damage. Arms has no casting prerequisite; Mysteries requires an ordinary offensive spell/power or blast. | P; E: ATTACK, CAST. |
| D05 / 5 | Aura of Conviction: activate 30s group buff. Protection +2 deflection AC; Restoration 5 HP/6s; Judgment +2 attack. Source and up to five player allies; ticks occur at 6, 12, 18, 24 and 30s for Restoration. | W/120/30; E: GROUP. |
| D06 / 6 | Invocation: pool 200, heal 240, or damage 120 respectively; cooldown remains 60s. | P upgrade; E: D03 keys. |
| D07 / 7 | +4 insight saves against fear and charm; no immunity or extra save. | P; E: SAVE. |
| D08 / 8 | Intervention: self/one grouped ally heal 150 and +4 resistance all saves for 18s. | S/180/18; E: HEAL, SAVE. |
| D09 / 9 | Calling totals become Protection +4 deflection AC; Restoration +20% healing; Judgment +4 attack/+8 damage. Aura totals become +4 AC, 10 HP/tick, or +4 attack. | P upgrade; E: D01/D05 keys. |
| D10 / 10 | Avatar of Faith: 24s self buff. Protection DR 15/—; Restoration causes Invocation's heal to also apply at 50% to up to five other group players; Judgment +20% ordinary weapon/spell/power damage. The group heal does not echo again or trigger on D08. | W/300/24; E: DR, GROUP, CAST. |

### 3.5 Archmage — IDs A01–A10

Requires no class level, but enrollment warns when no current casting option can use its bonuses. School choice is any existing real school with at least one known/prepared eligible class spell/power. Universalist is always selectable and covers all ordinary spells/powers/blasts at the reduced values below. No new spell list.

| ID / level | Exact benefit | Activation / classification |
|---|---|---|
| A01 / 1 | School specialty: +1 DC and +2 penetration for chosen school; Universalist: +1 penetration to all eligible casts. | P; E: CAST. |
| A02 / 2 | +4 resistance on saves against hostile spells/powers. | P; E: SAVE. |
| A03 / 3 | Arcane Surge: +15% ordinary spell/power/blast damage and class healing for 18s. | W/120/18; E: CAST. |
| A04 / 4 | Deep Reserves: choose PSP capacity +30 (requires PSP), or one bonus class slot per spell circle 1–3 in one existing casting class (requires that class's native slots), or Wellspring: self heal 100, S/180/0 (always available, including warlocks/noncasters). Slots enter spent on acquisition; normal recovery only. | P or S/180/0; E: RESOURCE, HEAL. |
| A05 / 5 | +8 competence Concentration, including only native checks that consult that skill. No universal interruption immunity. | P; E: SKILL. |
| A06 / 6 | Specialty totals: +2 DC/+4 penetration for school; Universalist +2 penetration all eligible casts. | P; E: CAST. |
| A07 / 7 | +4 penetration on all ordinary spells/powers/blasts, additive with A01/A06. | P; E: CAST. |
| A08 / 8 | Arcane Refuge: 200 temporary HP for 30s. | W/180/30; E: TEMP. |
| A09 / 9 | Surge becomes +25% damage/healing for 24s. | Upgrade W/120/24; E: CAST. |
| A10 / 10 | Arcane Apotheosis: +30% damage/healing on school spells (Universalist +20% all), +2 DC to those casts, +4 insight AC, 24s. Use highest damage/heal percentage with Surge; do not add them. | W/300/24; E: CAST, AC. |

### 3.6 Primal Sovereign — IDs P01–P10

| ID / level | Exact benefit | Activation / classification |
|---|---|---|
| P01 / 1 | Aspect: Beast +2 attack/+4 weapon damage; Storm choose fire/cold/electricity permanently and gain resistance 15 to it; Earth +2 natural armor/DR 3/—. | P; E: ATTACK, RESIST, AC, DR. |
| P02 / 2 | +80 maximum HP and +4 resistance saves against poison/disease. | P; E: STAT, SAVE. |
| P03 / 3 | Primal Strike: Beast one manual strike +40 physical; Storm single enemy 80 selected energy damage, Reflex DC half; Earth single enemy 60 bludgeoning, Reflex DC half. | S/30/0; E: ATTACK, DAMAGE. |
| P04 / 4 | Nature's Recovery: heal self 120. Use native legal restoration routing for undead rather than forcibly applying positive healing. | S/120/0; E: HEAL. |
| P05 / 5 | Bond: choose Companion—one existing owned native animal companion, eidolon, or dragon mount gets +80 max HP/+2 natural armor while live and owned; requires such a class feature—or Solitary—self +80 max HP/+2 natural armor. One designated companion only, no purchased pet or summoned swarm. | P; E: PET, STAT, AC. |
| P06 / 6 | Aspect totals Beast +4 attack/+8 damage; Storm resistance 30; Earth +4 natural armor/DR 6/—. | P; E: P01 keys. |
| P07 / 7 | Walking movement-point costs −30%, rounded up, minimum 1; +10 competence Survival. No faster command rate or restricted terrain bypass. | P; E: MOVE, SKILL. |
| P08 / 8 | Primal Guardian: DR 15/— and 100 temporary HP for 24s. | W/180/24; E: DR, TEMP. |
| P09 / 9 | Strike bonus becomes Beast +80 (Fortitude DC or −2 attack 12s); Storm damage 120; Earth damage 100 with Fortitude DC or native knockdown. Storm/Earth now use native hostile room-area selection; all normal area exclusions apply. | Upgrade S/30/0; E: ATTACK, DAMAGE, DEBUFF. |
| P10 / 10 | Avatar of the Wild: 24s. Beast +4 attack/+12 damage in addition to aspect; Storm +20% ordinary damage of chosen energy; Earth DR 15/— and +4 resistance all saves. | W/300/24; E: ATTACK, CAST, DR, SAVE. |

### 3.7 Legendary Trickster — IDs T01–T10

| ID / level | Exact benefit | Activation / classification |
|---|---|---|
| T01 / 1 | Edge: Precision +2 attack/+4 weapon damage; Deception +8 competence Bluff/Stealth; Mobility +2 dodge AC/+8 competence Acrobatics. | P; E: ATTACK, SKILL, AC. |
| T02 / 2 | +3 dodge AC and +3 resistance Reflex. | P; E: AC, SAVE. |
| T03 / 3 | Dirty Trick: one manual strike +30 physical damage; Fortitude DC or blindness for 6s. Damage still applies to blind-immune targets. | S/30/0; E: ATTACK, DEBUFF. |
| T04 / 4 | Escape Artist: +12 insight to defense against grapple/trip checks for 18s; no automatic escape from a grapple already established. This bounded defense replaces the outline's unspecified break-free ability. | W/90/18; E: MANEUVER. |
| T05 / 5 | Choose Precision Mastery: +3d6 sneak damage under native precision eligibility (requires sneak attack); or Opportunist: +8 physical weapon damage on all manual attacks without a precision condition. | P; E: ATTACK. |
| T06 / 6 | Edge totals Precision +4 attack/+8 damage; Deception +16 Bluff/Stealth; Mobility +4 dodge AC/+16 Acrobatics. | P; E: T01 keys. |
| T07 / 7 | Vanish: native invisibility for 18s; native hostile actions end it and detection still works. No forced end to combat or hidden teleport. | W/120/18; E: FORM. |
| T08 / 8 | Uncanny Survival: DR 15/— and +4 insight Reflex for 18s. | W/180/18; E: DR, SAVE. |
| T09 / 9 | Dirty Trick bonus +70 and blindness duration 12s, cooldown still 30s. | P upgrade; E: ATTACK, DEBUFF. |
| T10 / 10 | Impossible Escape: gain 200 temporary HP and native invisibility for 18s, immediately attempt one normal flee using legal exits. Can fail to leave; defenses remain. No guaranteed movement, remote destination, or bypass of no-flee rooms. | S/300/18; E: TEMP, FORM, MOVE. |

### 3.8 Ascendant Mind — IDs M01–M10

| ID / level | Exact benefit | Activation / classification |
|---|---|---|
| M01 / 1 | Discipline: Focus +2 ordinary spell/power penetration; Insight +2 insight AC; Will +2 insight Will saves. | P; E: CAST, AC, SAVE. |
| M02 / 2 | +6 resistance saves against fear/charm/confusion; context-based, no unconditional immunity. | P; E: SAVE. |
| M03 / 3 | Mind Lance: 80 mental damage (`DAM_MENTAL`) to one enemy, Will DC half; mind-affecting immunity negates it. | S/30/0; E: DAMAGE. |
| M04 / 4 | +12 competence Perception/Sense Motive. No ability to see every invisible/hidden creature automatically. | P; E: SKILL. |
| M05 / 5 | Choose Psionic Recovery: restore 15 PSP, never above max, requires native PSP; or Inner Renewal: heal self 120, always available. Reject a fully wasted use before cost; combat permitted. | S/180/0; E: RESOURCE, HEAL. |
| M06 / 6 | Discipline totals Focus +4 penetration; Insight +4 insight AC; Will +4 insight Will. | P; E: M01 keys. |
| M07 / 7 | +10 competence Concentration and +4 insight saves against stun/paralysis. | P; E: SKILL, SAVE. |
| M08 / 8 | Psychic Barrier: 200 temporary HP for 30s. | W/180/30; E: TEMP. |
| M09 / 9 | Mind Lance becomes 140 mental damage (`DAM_MENTAL`); a failed Will save also applies −2 attack for 12s. Mind-affecting immunity still negates the whole mental power. | P upgrade; E: DAMAGE, DEBUFF. |
| M10 / 10 | Transcendent Mind: +2 DC/+4 penetration to ordinary spells/powers/blasts and +4 insight AC for 24s; Mind Lance gains +40 damage during the window. | W/300/24; E: CAST, AC, DAMAGE. |

### 3.9 Master of Creation — IDs F01–F10

No crafting-class prerequisite. Signature focus is a permanent slot/category choice, not a new transferable item identity. Weapon means a wielded legal weapon or native unarmed attack with no wielded weapon; Armor means equipped body armor; Device means a held or wielded wand, magic staff, quarterstaff, spellbook, or instrument. Items do not acquire destiny properties when transferred. Bonuses stop while requirements are absent; cooldowns never reset on swaps.

| ID / level | Exact benefit | Activation / classification |
|---|---|---|
| F01 / 1 | Focus: Weapon +2 attack/+6 damage while eligible; Armor +3 natural armor; Device +2 penetration/+10% ordinary spell/power/blast damage while holding an implement. Noncasters should choose Weapon/Armor; Device cannot grant casting. | P; E: EQUIP, ATTACK, AC, CAST. |
| F02 / 2 | While focus is eligible: +80 max HP and +2 resistance all saves. | P; E: EQUIP, STAT, SAVE. |
| F03 / 3 | Ingenious Device, independent of focus: choose Bomb—single enemy fire 80, Reflex DC half; Salve—self/one grouped ally heal 120; Ward—self/one grouped ally 120 temporary HP for 30s. No item/charge consumption or created sellable object. | S/60/0 or 30; E: DAMAGE, HEAL, TEMP. |
| F04 / 4 | +10 competence all native Craft skill checks; Field Artisan also grants +10 competence Disable Device and Use Magic Device so the milestone has a noncrafting use. No free ranks, class skill conversion, automatic activation success, or discount. | P; E: SKILL. |
| F05 / 5 | Focus totals Weapon +4 attack/+12 damage; Armor +6 natural armor; Device +4 penetration/+20% spell/power/blast damage. | P; E: F01 keys. |
| F06 / 6 | Emergency Repairs: heal self 150 using normal restoration routing. | S/180/0; E: HEAL. |
| F07 / 7 | Shared Ingenuity: group +2 insight AC/+2 resistance all saves for 30s. | S/180/30; E: GROUP. |
| F08 / 8 | Device totals Bomb 140, Salve 220, Ward 220; cooldown becomes 45s. | P upgrade; E: F03 keys. |
| F09 / 9 | Eligible focus: DR 8/— and +2 additional resistance all saves (total F02/F09 +4). | P; E: EQUIP, DR, SAVE. |
| F10 / 10 | Magnum Opus: while focus remains eligible, 24s overcharge: Weapon +4 attack/+12 damage beyond F05; Armor DR 15/— and +4 deflection AC; Device +30% ordinary spell/power/blast damage (replaces F05's 20%) and +2 DC. Unequipping cancels window; no restart on re-equip. | W/300/24; E: EQUIP, ATTACK, DR, AC, CAST. |

### 3.10 Eternal Seeker — IDs E01–E10

Discovery pool: Blade (+2 attack/+4 weapon damage); Ward (+2 insight AC); Vitality (+80 max HP); Resolve (+2 resistance all saves); Lore (+8 competence Perception/Spellcraft/Use Magic Device); Arcana (+2 ordinary spell/power/blast penetration, requires eligible casting). Choose distinct entries; no repeated discovery in E01/E04/E07.

Technique pool: Strike (one manual strike +40 physical), Mend (self heal 120), Shelter (self 120 temporary HP for 30s), Spark (one enemy 80 fire, Reflex DC half). Techniques use S/60/0 except Shelter S/60/30. No class prerequisites. These are independent destiny adapters, not copied class commands with missing prerequisite state.

| ID / level | Exact benefit | Activation / classification |
|---|---|---|
| E01 / 1 | First Discovery: one entry from the exhaustive discovery pool. | P; E: DISCOVERY. |
| E02 / 2 | +2 insight Fortitude/Reflex/Will saves. | P; E: SAVE. |
| E03 / 3 | Borrowed Technique: one entry from the technique pool. | S/60/0 or 30; E: TECHNIQUE. |
| E04 / 4 | Second Discovery: a different discovery entry. | P; E: DISCOVERY. |
| E05 / 5 | Versatile Recovery: choose self restore 15 PSP (requires PSP), restore 60 movement points (requires max move >0), or self heal 120. No casting-slot recovery. | S/180/0; E: RESOURCE, HEAL. |
| E06 / 6 | First technique totals Strike +80, Mend 220, Shelter 220, or Spark 140. | P upgrade; E: TECHNIQUE. |
| E07 / 7 | Third Discovery: a third distinct entry. | P; E: DISCOVERY. |
| E08 / 8 | Prepared for Anything: choose Evasive (+4 dodge AC for 18s), Resolute (+6 resistance all saves for 18s), or Mobile (normal flee attempt plus +10 competence Acrobatics for 18s). No unrestricted teleport. | W/180/18; E: AC, SAVE, MOVE. |
| E09 / 9 | Master Seeker: double the numerical values of exactly one chosen discovery. Existing typed stacking still applies. | P; E: DISCOVERY. |
| E10 / 10 | Unbound Potential: choose a different second technique at its base values, or Perfect Technique—first technique cooldown 30s and totals Strike +120, Mend 300, Shelter 300, Spark 200. Two-technique option uses one shared 60s cooldown, preventing alternating burst uses. | P choice + technique activation; E: TECHNIQUE. |

### 3.11 Death Knight — IDs K01–K10

Death Knight is an evil undead martial destiny. Its complete milestone,
alignment-suspension, identity, action, cooldown, damage and survival contracts
are specified in the [phase 7 implementation plan](EPIC_DESTINY_IMPLEMENTATION_PLAN.md#proposed-death-knight-destiny).
The path remains staged until all ten milestones and their tests are complete.

## 4. Activity XP rules

### Caps, threshold table, and time

Global cap is 1,000; eight release categories each cap at 250; all counters are per character. Reset uses `floor(unix_timestamp / 86400)`. Store the greatest accepted day key; clock rollback cannot grant another reset. No manual/player timezone, daylight-saving adjustment, rollover, boosted cap, account multiplier, or spending of unused allowance.

| Level | Additional XP | Cumulative XP | Additional full-cap days | Cumulative days |
|---|---:|---:|---:|---:|
| 0 | 0 | 0 | 0 | 0 |
| 1 | 7,000 | 7,000 | 7 | 7 |
| 2 | 14,000 | 21,000 | 14 | 21 |
| 3 | 21,000 | 42,000 | 21 | 42 |
| 4 | 28,000 | 70,000 | 28 | 70 |
| 5 | 35,000 | 105,000 | 35 | 105 |
| 6 | 42,000 | 147,000 | 42 | 147 |
| 7 | 49,000 | 196,000 | 49 | 196 |
| 8 | 56,000 | 252,000 | 56 | 252 |
| 9 | 63,000 | 315,000 | 63 | 315 |
| 10 | 70,000 | 385,000 | 70 | 385 |

Level N threshold is `3500*N*(N+1)`, using checked 64-bit arithmetic. Level 10 saturates at 385,000. This is 385 full daily allowances / 55 weeks, not a wall-clock lock. No retroactive credit from the completion that raised a character to 30 or from a job begun before enrollment. A normally successful activity can earn even when its skill/ordinary XP is capped; no requirement to gain ordinary XP.

### Stable category registry and weights

Weights are initial deterministic tuning values, not measured claims about session length. All categories must use the single global award service. Reward tiers are trusted content configuration, never inferred from item price or supplied by the player. Content without required validated metadata gets no destiny reward until classified, with a staff diagnostic.

| ID | Category | Exact qualifying completion and base award | Per-day limit |
|---|---|---|---:|
| 1 | Combat | Natural world NPC death, victim level at least 25, not owned/summoned/charmed/test/protected. 10 XP for ordinary, 25 for configured elite, 50 for configured boss. Missing tier defaults ordinary if other facts are valid. One award per death/eligible owner. | 250 |
| 2 | Harvesting | Real successful material acquisition from a native resource/corpse; 10 XP per completed harvest cycle with nonzero base yield. Bonus yield/motes/critical successes do not increase it. One cycle, not one item/stack. | 250 |
| 3 | Crafting | Successful production/refining/enchanting job that consumes nonrecoverable inputs: `min(25, floor(native baseline work seconds / 6))`. Baseline >=6s, snapshotted before speed reductions, excludes idle/wait extensions; otherwise 0. Ammunition batches use one recipe job's baseline, never callback count or quantity multiplication. No repair/resize, free recombination, cancelled/failed job, or player-controlled duration credit. | 250 |
| 4 | Bounties | An accepted personal bounty contract successfully claimed: 100 XP. Credit once per immutable contract instance. Target kills already assigned to this bounty do not separately earn destiny XP. Clan bounties initially use existing native acceptance/claim restrictions. | 250 |
| 5 | Hunts | Eligible native hunt target completion: 125 XP per validated participant; exchange of hunt tokens earns 0. The same death cannot also be Combat/Bounty/Encounter XP. | 250 |
| 6 | Quests and missions | Valid completed quest/mission instance: 50 XP for ordinary, 100 advanced, 150 epic via explicit tier. Native repeat limits remain; at most one destiny-paid completion per authored quest vnum/player/day, even if ordinary rewards repeat. Procedural missions use their generator template ID for that limit. Supply/bounty/expedition claims do not also enter this bucket. | 250 |
| 7 | Expeditions and encounters | Completed expedition or configured encounter objective: 125 XP per validated participant. No payout at every phase or for entering a room; only configured terminal objectives, once per occurrence. | 250 |
| 8 | Logistics and service | Successfully claimed supply order, delivery, or gathering-service contract: 50 XP per immutable instance. Native consumed-material and ownership rules apply. No additional XP for the same claim through a generic quest hook. | 250 |
| 9 | Exploration (reserved, disabled) | No release earning. Enable only after persistent first-discovery objectives exist; future awards stay inside the same 1,000 global cap. | 0 |
| 10 | Utility challenges (reserved, disabled) | No release earning. Ordinary trap attempts, puzzles without durable completion, and player-placed traps do not award. Future classified objectives require a separate rules revision. | 0 |

Normal gathering then crafting then a genuine contract turn-in are distinct completed activities and can award their respective categories. Creating an item for a supply order can pay Crafting for the completed production job and Logistics for the separate consumed turn-in. The *same* callback or claim may never pay both. Crafting and Harvesting each combine all professions. No new faction membership requirement is added to the award service; native clan-only activities stay clan-only. At least Combat, Harvesting, Crafting, Hunts, and Quests must be functional without clan membership before release. Verify actual campaigns/content against this gate; do not silently claim that all eight are universally accessible.

### Attribution, participation, and repeat handling

1. Categorize a death per eligible character in this order: credited active hunt target, then credited bounty target, then configured encounter terminal death, then Combat. Bounty target deaths reserve their attribution but award 0 until contract claim; reaching a category cap does not reroute an event. One death cannot pay Hunts and an encounter terminal objective for the same player. Separate non-death terminal objectives remain separate events.
2. During a multi-target bounty/expedition, nonterminal deaths attached to the objective are suppressed from Combat if they already count toward that objective's destiny reward. Explicitly mark them, rather than relying on which callback arrives first. Persist terminal/death attribution before dispatching rewards.
3. Combat/hunt/encounter participants must be alive, level 30, enrolled, in the same room or native encounter area at completion, and have a useful hostile or support action in the previous 60s. Native group/encounter eligibility remains required. Owned companion actions resolve to the player once. No credit simply for being grouped, idle nearby, or making zero-effect actions.
4. Useful means native positive damage, effective healing of missing HP on an engaged ally, actual prevention/mitigation, or successful relevant debuff. Deduplicate an action application and never grant separate XP per action. Reuse captured clan combat facts, but do not require accepted clan membership or inherit its account-wide duplicate rule: destiny limits are per character.
5. Bounty/quest/service claims pay only the recorded rightful completing player. Group quests pay only players the native quest system marks complete. Existing ownership/repeat rules cannot be bypassed by destiny XP.
6. A replay key includes stable player ID, completion UUID, and event-kind namespace. Native rotating target IDs must include rotation/generation identity. A source timestamp is authoritative and immutable. Use a bounded replay lookup only if the source durably prevents replay after lookup eviction; otherwise keep a durable receipt. Migration keys are versioned per player.
7. Claim eligibility is snapshotted at actual activity completion. Do not stockpile pre-enrollment or below-30 completions for later destiny credit. A validated claim/reward commit is the completion boundary for turn-in categories; starting a job before eligibility still disqualifies it.
8. Failed harvesting explicitly pays 0 even if `gain_craft_exp()` awards skill XP. Failure paths cannot call the destiny success adapter. Successful repetitions pay until their category/global caps except quest/template daily restriction above. No extra per-prototype diminishing returns in version 1.

### Award transaction and late events

A typed source event carries owner, completion UUID, category, base amount, original completion timestamp, and trusted eligibility facts. Validate, reject replay, resolve period, clamp to the three ceilings, then durably commit the receipt, period counters, and cumulative XP together. Log base and actual award separately. Record a capped completion as processed even when actual award is 0; it cannot be reclaimed after reset.

Do not make two stores independently authoritative. Pfiles retain ordinary progress; MySQL owns temporal/activity state and retains the last committed recovery snapshot plus indexed receipts for completion events whose source is in SQL or can replay. A committed MySQL award stores the exact resulting XP and period usage, receipt and eligibility provenance; recovery reconciles it using a monotonic per-player award sequence, then checkpoints the pfile. A source claim must not become available for replay while destiny commit is pending. A failed award persistence produces a recoverable pending completion, never an unlocked power with uncommitted XP. The transaction implementation is phase 1/2 work; this is its required guarantee.

Resolve pending prior-period committed records before accepting new-period rewards. They use their recorded prior-period counters, not today's allowance. An uncommitted late event from an older period is rejected for destiny XP, logged, and never changes ordinary rewards. Keep sufficient journal history to finish committed records across offline/restart/reset. Clock rollback holds the last accepted period until server time catches up.

Daily usage never resets on login, respec, destiny/staff choice repair, death, or reconnect. Staff grants use a separate audit reason and are not normal play rewards. Reverting a mistaken grant does not refund daily allowance. No seasonal/event reward may bypass ceilings without a published economy revision.

### Active time and balance evidence

Target roughly 10–20 minutes of engaged play to fill a category and 45–90 minutes for a varied daily maximum, allowing travel/group overhead. These are test targets, not established measurements. Benchmark production harvesting/crafting cycles and representative combat/mission/hunt sessions before release. If categories miss these targets, adjust weights, not the 385,000 threshold or 1,000 daily cap. Long projects and rare bosses must remain optional because other category combinations reach the same cap.

## 5. Saved state and stable identifiers

Destiny IDs: 0 none; 1 Lich; 2 Vampire; 3 Eternal Champion; 4 Divine Exemplar; 5 Archmage; 6 Primal Sovereign; 7 Legendary Trickster; 8 Ascendant Mind; 9 Master of Creation; 10 Eternal Seeker; 11 Death Knight. Milestone IDs are `(destiny_id * 100) + level`, e.g. L01=101, V09=209, E10=1010, K01=1101. Display abbreviations do not become serialized IDs.

Persist schema version 1, destiny ID, cumulative XP (int64), validated branch enum values keyed by milestone, cooldown expirations, deity/school/energy/focus choices, migration version/source race/credited amount/legacy exception, feeding history, daily period/counters, award sequence, and required source receipts/journal references. Earned level is derived. Choice enum IDs begin at 1 in each table's printed order; 0 means pending. School/deity IDs use existing stable registries. Unlocked levels and active benefits are distinct: invalid or pending choices do not activate that branch.

Validation rejects out-of-range IDs, negative/overflowing XP, counters outside 0–cap, totals inconsistent with category sum, impossible branch duplicates, future schema versions, and cooldown overflow. Preserve diagnostic/raw backup data rather than guessing a valid character state. A missing destiny record in an old save initializes to none; a partially malformed record must not be treated as a fresh account with renewed daily allowance.

## 6. Verified mechanic reuse matrix

Evidence is from source bodies inspected during phase 0. The milestone classification indicates the work still required. Existing legendary APIs have item identity/economic assumptions; do not fabricate an item activation to use them for destiny powers. Extract neutral primitives or add destiny adapters with independent cooldown and ownership state.

| Key | Verified source / behavior | Reuse decision and bounded work |
|---|---|---|
| IDENTITY | `src/utils.h`: `IS_LICH`, `IS_VAMPIRE`, `IS_UNDEAD`, `CAN_USE_VAMPIRE_ABILITY`; `src/utils.c` sight and feeding checks | E: add player transformation trait query independent of perceived race; preserve NPC/subrace branches. Audit all callers for trait vs ability level vs display intent. |
| STAT | `src/race.c` stat assignments; `src/class.c` level-up HP/racial grants; `src/utils.c` HP display | E: new derived destiny contribution, migration provenance, no repeated base-stat mutation. |
| FEAT | `src/race.c` and `src/class.c` racial feat tables | E: source-aware effective feat grants, not free purchases. Suppress exact duplicates and retain independently purchased ranks. |
| AC | `src/fight.c` AC assembly includes natural armor and vampiric +6; `src/structs.h` existing typed bonuses | E: insert one typed/source-tagged destiny contribution and report it in displays. |
| SAVE | `src/magic.c` save pipeline; `src/legendary_techniques.c` context-specific signature saves; `src/epic_feats.c` mental save adapters | E: context-aware bonuses and explicit DC adapter. No generic immunity implied by a bonus. |
| SKILL | `src/spec_procs.c` skill consumers, `src/epic_feats.c` typed increment; `src/structs.h` competence type | E: route through existing skill-value computation; never grant ranks. |
| ATTACK | `src/act.offensive.c` manual attacks; `src/fight.c` hit/damage/unarmed calculation; `src/epic_feats2.h` attack begin/hit adapters | E: one packet-local signature bonus without another attack chain, plus passive queries. |
| MANEUVER | `src/act.offensive.c` native slam/maneuver check; `src/fight.c` maneuver offense/defense | E: bounded insight defense while native grapple/trip rules remain. |
| DR | `src/fight.c`: `compute_damage_reduction_full`, damage-type reductions; `src/magic.c` native DR records | E: destiny candidate layer and bypass support. Existing race checks add 4 for lich and 10 for vampire (vampire requires no sunlight). Replace player race contributions, preserve unrelated additive paths, then compare the new candidate. Do not add the legacy identity bonus again. |
| RESIST | `src/fight.c` cold/electricity vampire +10 and native immunity handling | E: parameterize destiny resistance/immunity without changing NPC constants. |
| SR | `src/magic.c`: `compute_spell_res` uses max for several racial/class floors | E: replace the player race check granting SR 15+character level with a milestone-gated destiny floor. Do not leave the identity check active at L01 and thereby grant L05 early. |
| TOUCH | `src/act.offensive.c`: `perform_lichtouch`, 10+INT mod+C d4, double healing to undead, Fort paralysis; command spends standard/daily uses | E: preserve damage/heal dispatch, add specified DC/durations/cooldowns and milestone checks. Existing locally calculated DC is not passed into the save call. |
| FEAR | `src/act.offensive.c`: `perform_lichfear`/callback, `aoe_effect`, Will, native fear/flee | E: use area selection/immunities with explicit DC, fixed seconds, one flee attempt. |
| SURVIVAL | `src/fight.c`: FEAT_LICH_REJUV at lethal hit restores full HP/move and uses `2*SECS_PER_MUD_DAY` event | E: ordered owner cooldown, percentage HP and no move restore; shared one-hit success exclusion. No new phylactery entity. |
| TIMER | `src/utils.c`: `get_daily_uses`, `start_daily_use_cooldown`; `src/mud_event_list.c` legacy events | E: new absolute-expiry destiny cooldowns, shared with aliases. Legacy “daily” recovery is a mud-day/use mechanism, unrelated to UTC destiny XP reset. |
| FEED | `src/utils.c`: `can_blood_drain_target`, feeding modifiers, cloak checks; `src/limits.c` sunlight/water tick | E: preserve legality/clock/cloak policy and actual 2d6 sunlight, not help's 1d6. Add safe noncombat feeding before V02 without granting combat drain. |
| BLOOD | `src/limits.c`: `vamp_blood_drain` reduces feeding clock, drains CON, deals 5, directly adds HP up to 2× max; `src/act.offensive.c` sets drain affect | E: retain tick concept; fix destiny path to no overheal, CON floor 1, legal targets, stable owner cooldown and absolute expiry. Do not copy unsafe direct HP/CON behavior. |
| DRAIN | `src/act.offensive.c`: `perform_slam` Will-based negative level and drainKilled marker | E: parameterize destiny DC/lifetime/cooldown; mark only legally drained NPC corpses. |
| FORM | `src/act.offensive.c`: vampiric shape/gas commands; `src/act.other.c`: `wildshape_engine`; `src/magic.c`: gas sets immaterial/levitate | U for wolf/bat template engine, E for lifecycle/actions/gas duration and invisibility adapter. Native gas duration is much longer than the proposed 60s. |
| CHARM | `src/act.offensive.c`: vampiric dominate calls `effect_charm`, sentience/gaze checks | E: add NPC-only gate, explicit DC, fixed 60s expiry, cooldown, and native follower validation. |
| SUMMON | `src/magic.c` Children/Spawn summon branches and `can_add_follower_by_flag`; `src/utils.c` spawn feats | U for native template choice; E for exact lifetime, corpse receipt, source ownership and restored cooldowns. No extra capacity. |
| HEAL | `src/magic.c`: `process_healing` and existing feeding modifiers | E: use native restoration hooks and legal undead routing; never bypass suppression or create uncapped direct HP writes. |
| TEMP | `src/epic_feats2.h`: temporary pool query/absorb/clear; `src/legendary_effects.h`: temp HP effect contracts | E: neutral recipient destiny pool/expiry independent of item ledger. |
| REGEN | `src/limits.c` vampire regen adds 5 plus an extra combat 3 in current path | E: explicit 6s destiny tick, no hidden combat extra, feeding/sun/water restrictions as specified. |
| DAMAGE | `src/magic.c` ordinary damage/save/area dispatch; `src/act.offensive.c` attack ability pipeline | E: bounded new payload adapters with existing types, saves, SR and area exclusions. |
| DEBUFF | `src/structs.h` affect/apply constants; `src/act.offensive.c` paralysis/fear/slam applications | E: source-tagged timed attack penalty/blindness/knockdown via native effects, fixed-second expiry and explicit DC. |
| CAST | `src/structs.h`: APPLY_SPELL_DC/PENETRATION/POTENCY; `src/epic_feats.h` discipline/penetration adapters; `src/legendary_techniques.h` cast hooks | E: scoped ordinary-cast selection, explicit school filters and once-only bonuses. |
| RESOURCE | `src/structs.h` spell-circle apply locations, PSP fields; native class slot and resource recovery | E: typed max capacity/spent bonus slots and bounded restoration. No new resource system or universal slot refund. |
| GROUP | `src/legendary_effects.h` group/room effect flags and techniques | E: extract source-safe recipient selection for destiny; capped player recipients, same-room snapshots, no legendary currency dependency. |
| MOVE | `src/movement_cost.c`/movement call sites; native `do_flee`; `src/legendary_techniques.h` walk/traversal hooks | E: movement-point discounts and legal flee attempts; no teleport or faster action cycle. |
| PET | `src/epic_feats2.h`: summon/companion ownership adapters; existing follower categories | E: one nominated native companion with source-derived bonuses and owner-change removal. |
| EQUIP | `src/legendary_equipment.c` and `src/epic_feats2.h` unwield lifecycle | E: simple slot eligibility query; no persistent item properties/UUID needed for focus. |
| DISCOVERY / TECHNIQUE | Above passive and activation primitives | E: fixed validated branch catalog; no dynamic copying of class command state. |
| AWARD | `src/limits.c` accepted XP; `src/crafting_new.c` successful job boundaries; hunt/mission/clan receipt systems | N: typed cross-system award registry, daily ledger and replay-safe journal; primitive completion facts can be reused, not their reward eligibility wholesale. |

Repository evidence also exposes misleading legacy metadata: lich SR help says both 15+level and 10+level, and vampire help says 1d6 sunlight while the tick deals 2d6. This specification selects explicit values. New tests must verify calculations, not assert help text as behavior.

## 7. Legacy undead inventory and migration comparison

### Grant sources and intended destination

| Legacy contribution | Source/ownership evidence | New destination and removal rule |
|---|---|---|
| Lich attributes: STR +0, CON/DEX/WIS +2, INT/CHA +6 | Both campaign branches of `src/race.c`; racial adjustment feat also registered | L01 derived adjustment. Remove actual race contribution once, not once per redundant declaration. No racial feat adds a second set. |
| Vampire attributes: STR +6, CON/DEX/CHA +4, INT/WIS +2 | `src/race.c`; FEAT_VAMPIRE_ABILITY_SCORE_BOOSTS metadata | V01 derived adjustment, one source. Do not infer extra base stat gains from the metadata feat. |
| +4 HP per attained character level | `src/class.c`: `advance_level` race switch; `src/utils.c` HP breakdown | L01/V01 +10+4*C derived max HP including the separate proven startup Vital contribution. Remove provably applied old racial HP before adding the destination package. Never subtract from unexplained saved HP blindly. |
| Lich natural armor | Five FEAT_ARMOR_SKIN racial grants in race/class tables | L03 +5 natural armor. Preserve purchased Armor Skin ranks; do not subtract five if not actually granted five. |
| Lich senses/skills | Ultravision feat, race sight checks, class-skill exception in `modify_class_ability`, and +8 race checks in `src/spec_procs.c` | L01 typed/source-aware bonuses; replace old race gates without adding a duplicate +8. Vampiric skill bonuses retain native sun/water suppression. |
| Lich unarmed | Free unarmed feats and race-based +C/2 damage in `src/fight.c` | L02 effective proficiency/damage floor. Remove racial ownership only; retain monk/class/purchased feat sources and stronger damage dice. |
| Lich SR/DR | Legacy feat markers are not the consumers: `compute_spell_res` checks IS_LICH for SR 15+level; `compute_damage_reduction_full` checks IS_LICH for flat +4 | L05 SR C+15; L03/L08 DR 4→8. Replace race-based consumers with milestone adapters; identity alone must not grant these early. |
| Lich fear/touch/rejuvenation | Command race gates; feats/event uses; lethal check in fight | L02/L04/L06/L09, retaining aliases with new milestone/cooldown checks. Remove old player daily-use path to avoid bypass. |
| Lich cold/electric immunity | Racial immunity feats in both race branches | L08 source-specific immunities, no double grant. |
| Vampire armor/resistance | FEAT_VAMPIRE_NATURAL_ARMOR +6 in fight; cold/electric feat +10 | V03; new level 10 values unearned at migration. Preserve native ability suppression in sun/water. |
| Vampire DR | Metadata describes magic+silver bypass; `compute_damage_reduction_full` actually adds flat 10 when IS_VAMPIRE and not in sunlight | V03 explicit DR adapter with both bypass properties required and sun/water suppression. This changes actual bypass/stacking behavior; do not copy the old unconditional +10 and also apply a new layer. |
| Vampire fast healing | `hit_gain` has +5, plus +3 during combat outside the inner sunlight conditional | V03/V08 fixed 5→8 HP/6s, disabled entirely in sunlight/water. Intentional normalization. |
| Feeding and weaknesses | Feeding clock affects saves, attack/damage/heal; cloak; `limits.c` actual 2d6 sun and HP/3 water | V01 preserve clock/modifier/cloak rules and hazards; add target safety. Vampiric skills retain sun/water suppression; attribute package and undead identity persist. Restore noncombat feeding at V01 so character is not unable to feed until V02. |
| Vampire blood drain | Existing combat drain and tick | V02/V07 bounded version; CON floor and no 2× max HP overheal are deliberate fixes. |
| Vampire dominate/forms/minions/spawn/slam | Existing act.offensive/wildshape/magic branches | V04–V09 with native templates but specified finite lifetimes/DC/cooldowns. No extra followers. |
| Vampire six bonus feats | Direct free race assignments plus aggregate bonus feat metadata | V09 effective grants for six feats; the aggregate marker is not another six awards. |
| Vital/Hardy markers | Shared racial grants for both undead | Retain effective compatibility markers at L01/V01. `src/class.c` startup race switch applies +10 HP (Vital), and level-up race switch adds +4/level; the feat marker itself is not another HP grant. Explicit destiny package is +10+4*C, with no additional Hardy +C. Account for proven saved startup HP in removal; independently earned sources remain. |
| Equipment restrictions | Anti-lich, anti-vampire, vampire-only, cloak logic and race checks | Query transformation identity independent of human base race. Revalidate worn gear after conversion and explain illegal equipment. NPC restrictions unchanged. |
| XP cost and unlock | `src/class.c` campaign-specific old race XP multipliers; account/creation gates | Human normal progression after migration; no destiny XP multiplier. Keep ordinary XP value/classes unchanged. Disable old PC race acquisition, preserve race decoding and NPC data. |
| Quest transformation | `src/quest.c` sets race, invokes class respec, clears ordinary XP and assigns evil alignment | Replace with enrollment/unlock adapter; migration never invokes old reward handler. |

### Level 3 conversion and later milestones

At migration both paths receive only their first three milestones: undead identity, the stated attribute and HP package, and their level 2 and 3 abilities. Later powers, including Lich Rejuvenation and Vampire spawn and level 9 bonus feats, remain locked until earned. No later branch is selected. Each converted character receives two ability-score boosts to spend in study; do not replay prior level-ups or award repeated skill/feat points.

Intentional differences: former racial XP multipliers disappear; race-based SR/DR become explicit milestone contributions (lich SR retains 15+C, physical DR layering and vampire bypass change); all destiny active powers have the documented cooldown/duration/DC; vampire CON cannot be drained below 1; Blood Drain cannot overheal; vampire fast healing has a fixed six-second cadence and stops in sunlight/water; control/minion durations are bounded; lich Rejuvenation is 50% HP/600s before level 10 and restores no move. These can reduce or increase old power. The phase 8 legacy comparison must quantify the effect on representative saves before release.

Legacy cooldown conversion: map old ability event time to the same destination ability; new cooldown expiry is the later of old expiry and the new normal cooldown from migration time for any ability recorded as spent. Preserve the later timer without recreating uses. Old transformation/form affects are unwound through native cleanup before recomputation. Existing unrelated buffs and class state survive. Existing undead pets are revalidated under current follower rules; do not duplicate them. Their remaining lifetime cannot increase; replace indefinite old destiny-origin minion lifetime with the destination ability's maximum remaining duration and log it.

### Removing old contributions without destroying earned progression

1. Inventory a detached loaded character and its raw saved feat/stat/HP values. Record exact race, campaign, classes, attained levels, racial grant records, cooldowns, forms, gear, and any existing destiny state.
2. Enumerate native race/class grants at attained levels to build an expected racial contribution ledger. A declaration in both tables is not evidence of two applied grants. Compare expected values against actual stored values and the normal rebuild path.
3. Remove only proven racial contributions. Keep independently purchased/class-granted feat counts. For saved base-stat/HP uncertainty or conflicting destiny records, stop that character's write and emit a repair report. For racial feats, subtract one rank per entry in the race registry, down to zero, as requested. Do not call a full respec, subtract guessed totals, reset classes, or globally grant compensation feats.
4. Apply campaign human baseline and source-derived destiny benefits using one recomputation path. Never replay prior human level-up events. Missing historical human entitlement data is a flagged per-character repair, not an automatic extra pool of spends.
5. Commit human race, matching destiny, 42,000 XP, migration provenance/version, mapped cooldowns, and derived/base corrections together under checked persistence. No ordinary XP or alignment edit, no daily-counter reset, no HP/PSP/move refill.
6. On rerun, a matching completed migration is a no-op. Matching partially journaled work is recovered; conflicting destiny state is reported. Produce a before/after benefit and save diff. Backups restore the complete character, not just its race field.

The login migration counts repeated assignments in the race registry once each and clamps saved feat ranks at zero. Backups are the agreed rollback method.

## 8. Class/theme coverage and branch behavior

| Theme | Strong starting choices | Explicit unsupported-build alternatives |
|---|---|---|
| Weapon/unarmed/knights/berserkers | Eternal Champion, Primal Sovereign, Divine Exemplar | Signature strikes use native unarmed or weapon attack; no spell prerequisite. |
| Rogues/assassins/duelists/shadow classes | Legendary Trickster, Vampire, Eternal Seeker | T05 Opportunist requires no sneak attack; blind-immune enemies still take strike damage. |
| Prepared/spontaneous arcane/warlock | Archmage, Lich, Master of Creation | A04 Wellspring requires no slots/PSP; Universalist includes blast. |
| Cleric/paladin/blackguard/inquisitor | Divine Exemplar, Eternal Champion, Eternal Seeker | Arms versus Mysteries, restoration follows native undead legality; evil deities receive a complete path. |
| Druid/ranger/shifter | Primal Sovereign, Eternal Champion | Solitary branch if no persistent eligible companion. Existing forms do not stack. |
| Psionicist/monk | Ascendant Mind, Eternal Champion, Eternal Seeker | Inner Renewal for no PSP; mental power is a granted innate payload, not a free psionic spell list. |
| Summoner/dragonrider | Primal Sovereign, Archmage, Eternal Seeker | Eligible eidolon/mount bond has no extra slot; ordinary-cast enhancements do not silently buff all minion attacks. |
| Artificer/alchemist/crafter | Master of Creation, Archmage, Eternal Seeker | Signature devices need no craft skill; F04 also grants field utility checks. |
| Bard/multiclass/hybrid | Divine Exemplar, Legendary Trickster, Eternal Seeker | Curated independent techniques and multiple meaningful passive choices. |

If a temporary respec removes a branch prerequisite, keep its saved choice, suspend the unavailable portion, and explain why. Never silently switch to the alternative, grant replacement ranks, or refill casting resources. Already owned nonstacking feats grant no replacement feat; milestone packages must display duplicate suppression. Later balance evaluation must measure actual useful benefits rather than counting legal enrollment as class coverage.

## 9. Phase 0 completion and handoff

- [x] Specify all 100 levels with exact initial effects and complete branch pools.
- [x] Define inherited action/resource/target/save/stacking/persistence contracts.
- [x] Classify mechanic reuse versus extensions/new award infrastructure with inspected evidence.
- [x] Inventory undead grants, metadata/calculation mismatches, removal ownership and migration changes.
- [x] Fix eight release XP categories, weights, caps, source attribution, reset and replay rules.
- [x] Fix all thresholds; the migration head start was subsequently revised to 42,000 XP.
- [x] Resolve alignment changes, below-30 legacy characters, missing build resources and duplicate feats.
- [x] Record validation gates and separate initial numerical choices from measured balance.

Phase 1 is implemented: see [Core model and persistence](EPIC_DESTINY_PHASE_1.md). Next is phase 2 activity integration, using that validated state, threshold/cap rules and durable journal. No ability availability or migration until their dependent implementation phases pass. Phase 8 still owes real session timing, build comparisons, numerical balancing, and live-content access verification. Those are scheduled validation work, not unspecified phase 0 rules.
