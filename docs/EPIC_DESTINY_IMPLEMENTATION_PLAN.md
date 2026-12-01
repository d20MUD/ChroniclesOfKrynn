# Epic Destiny Implementation Plan

Status: phases 0–5 are complete; phase 6 has isolated native login and recovery validation; phase 8 balance and release work remains in progress. Lich, Vampire, Champion, Divine Exemplar, Ascendant Mind, Primal Sovereign, Legendary Trickster, Master of Creation and Eternal Seeker are selectable. Archmage is enabled; see its implementation notes for deployment prerequisites and acceptance coverage. Death Knight is enabled; see its implementation notes for acceptance coverage and deployment guidance.

Phase 0 deliverable: [Version 1 specification](EPIC_DESTINY_PHASE_0_SPECIFICATION.md). It defines the exact milestone tables, XP policy, reuse matrix, migration comparison, and decisions. Its rules supersede earlier tentative wording; numerical balance and session timing remain phase 8 validation work.

Design reference: [Epic Destiny Progression Outline](EPIC_DESTINY_PROGRESSION_OUTLINE.md).

## Scope and agreed requirements

- Unlock a separate progression system for level 30 player characters.
- The original ten destinies each contain ten meaningful levels: Lich, Vampire, Eternal Champion, Divine Exemplar, Archmage, Primal Sovereign, Legendary Trickster, Ascendant Mind, Master of Creation, and Eternal Seeker. Add Death Knight as a proposed eleventh path, subject to the design and release work below.
- Progress through destiny experience rather than additional character levels. Earn it through varied normal activities, including harvesting, crafting, mob kills, bounties, and hunts.
- Enforce both a total daily destiny XP cap and individual daily activity-category caps. Full progression should take at least 55 weeks at the daily maximum: one week to earn level 1, then two additional weeks for level 2, through ten additional weeks for level 10.
- Provide viable choices across alignments and class themes.
- Grant one free general epic feat at destiny levels 2, 4, 6, 8 and 10, spendable through study in addition to that level's ability.
- Keep ordinary destiny progress in pfiles; persist timers, daily/activity tracking and durable completion recovery in MySQL.
- Convert existing lich and vampire player races to human, assign their matching destiny, and grant a substantial destiny XP head start.
- Prefer existing combat, feat, affect, cooldown, companion, and spell mechanics. Evaluate small new mechanics individually.
- Preserve ordinary class progression, epic feats, perks, and legendary item progression as separate systems with explicit stacking rules.

## Repository findings

| Area | Current integration points | Implication |
|---|---|---|
| Experience | `src/limits.c`: `gain_exp()` delegates to `gain_exp_with_source()` | Use accepted kill/quest award boundaries where appropriate, plus direct completion hooks for activities that do not award ordinary character XP. A generic XP hook alone is insufficient. |
| Award provenance | `src/legendary_earnings.h`: `legendary_xp_context` identifies kill, quest, trap, and damage origins | Reuse server-provided source facts where suitable; do not require ownership of legendary equipment or a legendary wallet. |
| Activity completion | `src/crafting_new.c`, `src/craft.c`, `src/wilderness_crafting_bridge.c`, `src/hunts.c`, `src/missions.c`, and clan objective/expedition/delivery modules | Audit successful completion paths, including parallel legacy implementations, and publish typed activity events exactly once. |
| Character persistence | `src/players.c`: ASCII loading and `save_char_checked()` | Add versioned, backward-compatible destiny fields and checked persistence. Audit initialization and derived-stat rebuilding. |
| Character data | `src/structs.h`, accessors in `src/utils.h` | Keep durable player state separate from transient combat state. |
| Racial abilities | `src/race.c`, `src/class.c`, `src/feats.c` | Existing undead benefits come from several sources. Build an ownership inventory before replacing racial grants. |
| Identity checks | `src/utils.h`: `IS_LICH`, `IS_VAMPIRE`; direct race comparisons throughout the code | Separate base race, destiny identity, undead traits, and NPC/subrace behavior. |
| Transformation quests | `src/quest.c`: lich/vampire rewards set race, respec classes, reset XP, and force alignment | Replace this path before enabling new destiny acquisition. Migration must not invoke it. |
| Content and editors | `src/quest.c`, QEDIT, race help, character creation, and item restrictions | Update acquisition, displays, validation, and legacy quest compatibility together. |
| Verification | Existing focused runners under `tests/`, including legendary earning and persistence tests | Follow the repository's production-adapter test approach. Use disposable data for migration and persistence tests. |

These are initial integration points, not an exhaustive audit. Recheck the working tree before implementation and preserve unrelated changes.

## Gameplay baseline after phase 0

These rules are fixed for implementation version 1 in the phase 0 specification. Changes require updating that specification and affected help/tests together.

- Selecting a destiny at character level 30 starts at destiny level 0, with zero destiny XP. Earn the first ability milestone at level 1 after seven fully capped days; later milestones follow the schedule below. This supersedes the previous immediate level 1 proposal. Before level 1, selecting Lich or Vampire does not transform the character or impose undead weaknesses.
- Destiny XP is cumulative, nonnegative, and stored in a checked 64-bit integer. Derive earned level from the configured threshold table; do not maintain a second authoritative level counter.
- Award destiny XP from validated, categorized activity completions, independently of ordinary character XP. Use normalized activity weights; do not apply ordinary XP, account, happy-hour, or destiny bonuses to these awards by default.
- Enforce per-character global and per-category daily caps through a single award service. Normal gameplay rewards continue when destiny XP is capped. See the activity and pacing rules below.
- Earn destiny XP only while eligible and enrolled. Do not convert historical character XP or bank pre-enrollment XP by default.
- Death does not remove destiny XP or levels. XP stops at the level 10 threshold, with no hidden surplus bank.
- Select one destiny. Independent destiny respec permits switching paths, preserves earned XP/levels, daily usage and cooldowns, clears destiny choices, and removes/refunds only tracked destiny-funded feat purchases. Character levels and ordinary feats remain.
- Destiny progression does not grant another follower slot, new action slots, general class levels, or automatic access to another class's spell list.
- All ordinary target, PvP, immunity, room, travel, and follower rules continue to apply to destiny abilities.
- Permanent benefits are derived from destiny state. Acquisition, login, and recalculation must not refill resources or repeatedly add bonuses.

## Destiny XP economy and pacing

### Required behavior and numerical scale

The daily total ceiling, category ceilings, varied normal activity earning, and slow level schedule are requirements. The XP scale, eight release categories, reset time, and award policies are fixed in the phase 0 specification; exploration and utility objectives remain reserved categories with no release payout.

- **Global cap: 1,000 destiny XP per character per day.**
- **Category cap: 250 destiny XP per character per day.** At least four different categories are needed to reach 1,000; players can also combine partial progress from more categories.
- Enable more than four accessible categories, so maximizing progress does not require every system every day. Avoid mandatory clan membership, a particular profession, alignment, or group composition.
- Multiple professions or harvesting skills share their parent category allowance. Adding a new subtype must not secretly increase earning capacity.
- Category limits are independent. Reaching the Crafting cap leaves Harvesting, Hunts, and other allowances available, up to the global ceiling. No category can consume another category's unused allowance.
- The actual award is `min(validated base award, remaining category allowance, remaining global allowance, XP remaining to level 10)`.
- Reset: one fixed daily boundary at 00:00 UTC, shown in help and as a countdown. It is never per player; daylight-saving changes must not create additional resets.
- Caps and progress belong to the character, with no trade or account transfer. Do not introduce an account-wide cap without a separate design decision.
- Unused allowance expires daily. No rollover, rested pool, paid bypass, XP multiplier, or catch-up award may exceed the daily global/category caps. Optional future catch-up can help earn the same daily allowance faster.
- The one-time legacy lich/vampire head start is a documented migration exception: add it directly to cumulative XP, record it separately, and do not consume daily allowance. Staff corrections are separately logged repairs, not a player earning source.

### Ten-level schedule

Enrollment is level 0. Earning level **N** costs **N additional weeks** at the daily maximum. Thus the cumulative minimum is `7 × N × (N + 1) / 2` fully capped days. At the fixed cap, each additional week costs 7,000 destiny XP.

| Level earned | Additional full-cap days | Additional XP | Cumulative XP | Cumulative full-cap days | Cumulative weeks |
|---|---:|---:|---:|---:|---:|
| 1 | 7 | 7,000 | 7,000 | 7 | 1 |
| 2 | 14 | 14,000 | 21,000 | 21 | 3 |
| 3 | 21 | 21,000 | 42,000 | 42 | 6 |
| 4 | 28 | 28,000 | 70,000 | 70 | 10 |
| 5 | 35 | 35,000 | 105,000 | 105 | 15 |
| 6 | 42 | 42,000 | 147,000 | 147 | 21 |
| 7 | 49 | 49,000 | 196,000 | 196 | 28 |
| 8 | 56 | 56,000 | 252,000 | 252 | 36 |
| 9 | 63 | 63,000 | 315,000 | 315 | 45 |
| 10 | 70 | 70,000 | 385,000 | 385 | 55 |

These are earning-day estimates, not separate elapsed-time locks. A player who caps on both sides of a reset earns two daily allowances; 385 allowances remain necessary. At a steady 50% of the maximum each calendar day, completion takes approximately 770 days; capping five days per week takes 77 weeks. Migration credit shortens the remaining schedule intentionally.

Keep the daily cap and threshold schedule versioned together. Adding more categories provides alternative routes to the same daily maximum rather than faster overall progression. Changing weights affects time spent earning a day's allowance; changing the cap without matching thresholds changes the entire long-term schedule and needs an explicit economy revision.

### Activity categories and additional variety

Use distinct gameplay loops as categories rather than making every reward callback its own bucket. Entries below distinguish existing code candidates from features whose completion tracking still needs verification.

| Category | Eligible activities and integration candidates | Eligibility and overlap rules |
|---|---|---|
| Combat | Meaningful mob kills, solo or grouped; accepted kill paths in `src/limits.c` and their callers | Exclude pets, friendly/player-created targets, trivial targets, and PvP farming. Credit qualifying group participants, not just the killing blow. Hunts/bounties use their dedicated category. |
| Harvesting | Successful gathering across supported skills and legacy/new paths in `src/crafting_new.c`, `src/craft.c`, and `src/wilderness_crafting_bridge.c` | Award real successful harvests; normalize base work rather than boosted output stacks. All harvesting professions share one daily bucket. |
| Crafting | Successfully completed items, consumables, and supported production jobs | Normalize difficulty and work; credit the actual crafter once per job. Failed/cancelled work, repeated salvage/recraft loops, and trivial mass production cannot create unlimited credit. Batch size and callback splitting must not inflate awards. |
| Bounties | Validated personal bounty objectives/completions, including `src/clan_objective_runtime.c` candidates | Establish which bounty systems exist in every supported campaign. Do not count the same target kill as Combat, Hunts, and Bounties; use one explicit objective attribution. |
| Hunts | Completed eligible targets/claims in `src/hunts.c` | Award once per qualifying target completion per participant, not again for reward exchanges or currency spending. Preserve existing party eligibility. |
| Quests and missions | Authored quests in `src/quest.c` and repeatable mission completions in `src/missions.c` | Weight meaningful completions and preserve native repeat restrictions. Contract turn-ins belong to their dedicated category, not also generic quests. |
| Expeditions and encounters | Eligible completion/milestone events in `src/clan_expedition_runtime.c` and related modules; other encounter systems after audit | Award verified participation in completed objectives. Do not create a second kill award; avoid simply granting credit for being grouped or present. Provide alternatives to clan-only access before relying on this category. |
| Logistics and service contracts | Supply orders, delivery, and gathering-contract turn-ins in `src/clan_delivery_runtime.c`, `src/clan_objective_runtime.c`, and related modules | Credit the actual completed service, with provenance and native restrictions. Buying/transferring the same items back and forth does not create repeated credit. Gathering actions and a later genuine contract completion are distinct stages. |
| Exploration and discovery (candidate) | New area/landmark discoveries, existing treasure objectives, or verified exploration milestones | Audit persistent discovery support first. No XP for repeatedly crossing rooms, teleporting between familiar places, or idle movement. If new tracking is substantial, add this later without changing the global ceiling. |
| Challenges and utility objectives (candidate) | Meaningful trap disarming, puzzles, rescues, or other existing objective completions after audit | Award durable completed objectives, not repeated attempts, self-placed traps, or spammed commands. Do not grant a separate award when already included in a quest completion unless it is an explicitly distinct stage. |

Fishing or other gathering variants belong under Harvesting if supported; enchanting, brewing, and similar production belong under Crafting. Boss/dungeon completions may qualify as encounter objectives after audit, but ordinary boss kills alone remain Combat. Player trading, gold movement, item purchases, idle time, and repeated buff/heal casts are not suggested earning categories.

### Award tuning and participation suggestions

- Decouple destiny awards from raw normal XP and profession XP. A meaningful activity can still award destiny XP when level 30 character XP or a mastered profession no longer advances.
- Set per-completion awards from verified difficulty/work bands rather than unrestricted item value or sale price. Do not pay per button press, attempted craft, damage tick, or harvested bonus unit.
- Balance approximate active effort across categories so crafting or harvesting is not a token chore beside lengthy hunts. Measure realistic solo and group sessions before setting per-action weights; calendar caps alone do not determine session length.
- Offer ordinary and advanced content in each category where practical. A player should not need scarce world bosses or a specific profession to reach the daily maximum.
- Use existing participation checks for support/healing/tanking contributions. Prefer credit at encounter completion rather than a separate healing category that rewards arranged damage and repeated recovery.
- Keep source attribution visible. Show the actual category awarded, capped amount, and remaining allowance; never silently reroute a capped hunt into Combat or a contract into Quests.
- Do not add a diversity multiplier on top of the caps initially: category ceilings already reward variety and the timetable remains easy to understand.
- Consider a non-power enrollment title and a progress display for the first week. Do not grant the level 1 mechanical package early, and do not impose transformation drawbacks at level 0.
- Track category participation, time to cap, rejected/replayed completions, and daily totals. Review access differences between class themes and alignments before release.

## Phase 0 — Complete: rules and mechanic inventory

Deliverable: [Epic Destiny Phase 0 Specification](EPIC_DESTINY_PHASE_0_SPECIFICATION.md).

- [x] All 100 milestone effects and exhaustive branch choices, with inherited action/resource/target/save/stacking/persistence contracts.
- [x] Source-backed mechanic reuse matrix distinguishing reuse, extensions, and new award infrastructure.
- [x] Undead stat/feat/HP/identity inventory, known metadata discrepancies, source ownership, and old-versus-new migration comparison.
- [x] Eight release activity categories with deterministic initial weights, 1,000 global/250 category caps, UTC reset, attribution/participation rules, and durable award requirements.
- [x] Thresholds from 7,000 to 385,000 XP; 42,000 XP / level 3 migration head start, leaving 343 fully capped days.
- [x] Alignment and class/build alternatives, duplicate feat handling, and branch suspension on respec.
- [x] Below-30 legacy conversion preserves level 3 benefits through an explicit exception; further earning requires character level 30.

The specification uses existing lethal-hit prevention for the lich capstone, avoiding a new physical phylactery/remote resurrection system. It fixes initial numerical values for implementation; production balance measurements and content-access checks remain phase 8 work.

## Phase 1 — Complete: core model and persistence

Implementation and verification details: [Phase 1 foundation](EPIC_DESTINY_PHASE_1.md). Modules: `src/epic_destiny.h`/`.c`, `src/epic_destiny_persistence.h`/`.c`, and `src/epic_destiny_player.h`/`.c`. The catalog lives in the core module.

1. Define stable destiny, ability, and branch IDs. Never derive saved IDs from display names or reorder existing race IDs.
2. Store schema version, selected destiny, cumulative XP, permanent choices, migration version, and necessary durable activation state on the player. Also persist the daily reset key, global/category earned counters, and bounded completion receipts needed for replay protection; save daily usage and lifetime XP as one consistent award.
3. Add narrowly scoped APIs for eligibility, selection, XP awards, level derivation, ability availability, and state validation.
4. Add backward-compatible player-file parsing and writing. Old saves initialize to no destiny; validate IDs, choices, integer ranges, and incompatible combinations. Invalid state must not activate abilities and must remain diagnosable.
5. Audit character creation, load completion, copyover, extraction, respec, and stat recalculation for initialization and preservation.
6. Integrate new source files into both `CMakeLists.txt` and `Makefile.am` and regenerate derived build files only as required by repository practice.

Acceptance: old saves load; new state round-trips; repeated stat rebuilds do not stack effects or refill resources; malformed or future-version records do not grant power.

## Phase 2 — Complete: activity awards, daily caps, and progression

Implementation details: [Phase 2](EPIC_DESTINY_PHASE_2.md). Modules: `epic_destiny_earnings`, `epic_destiny_runtime`, `epic_destiny_mysql` and the player adapter, with direct successful-completion hooks.

1. Audit the actual successful completion/claim boundaries for every enabled activity, including older crafting/harvesting paths, hunt group rewards, repeatable missions, contracts, and expeditions. Award even when ordinary character XP is absent or skill XP is already capped.
2. Publish server-generated events containing player identity, stable category, completion/source identity, eligibility, normalized base award, and time. Do not infer the category solely from `GAIN_EXP_MODE_QUEST` or player command text.
3. Reuse existing kill/quest provenance and completion receipts where suitable, independently of legendary currency or clan membership. Add direct adapters where ordinary XP hooks cannot identify the activity correctly.
4. Attribute a completion to exactly one category. A hunt target's kill routes to Hunts rather than also Combat; a bounty kill routes to Bounties. Separate real stages, such as harvesting materials and later completing a crafting job, can earn separately. Define overlap precedence in the registry and retain completion IDs through callbacks.
5. Apply eligibility and replay validation, resolve the current reset period, calculate the normalized award, and clamp it to both remaining category and global allowance and remaining lifetime XP. Use checked arithmetic. Commit the receipt, daily counters, and lifetime XP together before notifications or ability unlocks.
6. Implement lazy reset using a fixed server reset boundary; reconnecting, restarting, changing destiny, and staff character edits cannot refresh allowance. Classify an event by its original authoritative completion time, so retry after reset cannot become a new award. Late prior-day events must be recovered against that period's allowance or rejected, never charged to the new day.
7. Specify a durable claim/write order for rewards persisted outside player files. If a completion can be retried or replayed, reuse its durable receipt or add a small journal; checked player saving alone does not make cross-store reward processing atomic. Recover partial writes without duplicate XP or permanent loss of a committed award.
8. Derive levels from cumulative thresholds, handle migration/staff awards that cross several thresholds, and display earned XP, levels, powers, and required choices. Ordinary activity awards normally advance at most one level because of the daily ceiling.
9. Add `destiny progress` showing total XP, next milestone, today's global/category usage, reset countdown, eligible activities, and remaining full-cap days. Throttle capped-category messages rather than spamming every action.

10. Integrate the five even-level bonus epic feat points into study, with pfile spending, cancellation safety and respec refunds.

Acceptance: all enabled activity categories award through production completion paths; global and category caps survive reconnect/restart; overlapping callbacks and claims award once; missing skill/character XP does not block valid activity awards; maximum-rate simulation reaches levels on days 7, 21, 42, 70, 105, 147, 196, 252, 315, and 385.

## Phase 3 — Complete: shared ability integration

Implemented modules: `src/epic_destiny_effects.c` and `src/epic_destiny_commands.c`. See [Phase 3](EPIC_DESTINY_PHASE_3.md) for supported adapters, commit policy, lifecycle, validation and remaining path-specific work.

1. Add central queries for destiny benefits and use them from existing combat/stat calculations. Avoid writing permanent bonuses into base stats.
2. Reuse existing affect and action scheduling machinery for activations. Tag effects with their source so removal does not strip unrelated buffs.
3. Define stacking with racial abilities, class features, epic feats, spells, and legendary equipment. Use the existing applicable bonus rules rather than inventing universal stacking.
4. Store cooldown expirations on the player and preserve them through reconnect, copyover, and restart. Prevent simultaneous commands from spending or firing the same ability twice.
5. Validate conditions before committing cost/cooldown, then execute under a documented failure/refund policy.
6. Reuse native companion ownership, targeting, immunities, and area-effect exclusions. Keep companion-triggered cooldowns on the owner.
7. Implement builds' approved alternatives through explicit catalog choices, not implicit grants of every variant.

Acceptance: each shared effect has a tested production integration; existing abilities keep their behavior; save/load and repeated activation cannot duplicate benefits.

## Phase 4 — Complete: Lich and vampire abilities and identity

Implementation and verification details: [Phase 4](EPIC_DESTINY_PHASE_4.md).

1. Implement the two complete ten-level tables behind an availability gate.
2. Separate base race from destiny transformation identity and from particular traits. Audit `IS_LICH`, `IS_VAMPIRE`, direct race comparisons, polymorph, disguise, undead detection, and healing/damage interactions.
3. Preserve NPC racial lich/vampire behavior and vampire subrace behavior. Retain race constants for existing world data and legacy player-file decoding.
4. Grant only abilities unlocked by destiny level; do not attach the entire old race package to the new destiny flag.
5. Update stat/HP calculations, feeding, weaknesses, forms, cooldown displays, equipment restrictions, and ability command eligibility.
6. Extend existing lethal-hit rejuvenation with the specified level 6/10 healing and cooldown values. Use the shared survival-effect ordering; no new physical phylactery or recovery destination is required.

Acceptance: human destiny characters receive the correct benefits at all ten levels; NPCs and subraces still work; missing milestones cannot be used through old commands or racial checks.

## Phase 5 — Complete: acquisition and player interface

Implementation and verification details: [Phase 5](EPIC_DESTINY_PHASE_5.md). All eleven paths are selectable with their enabled-by-default gates.

1. Add `destiny` status, list, inspect, select, choice, and ability-use flows, using existing command conventions. Final command syntax is chosen during implementation; ability IDs and gameplay contracts come from the phase 0 specification.
2. Show all ten milestones, XP to the next level, eligibility, costs, cooldowns, and branch choices before selection.
3. Require explicit in-game confirmation of permanent selection. Revalidate state on confirmation; save successfully before publishing newly selected benefits.
4. Replace old transformation quest actions with validated destiny acquisition/unlock behavior. Remove their forced class respec, ordinary XP reset, and automatic alignment assignment.
5. Update QEDIT validation and reward previews; interpret legacy lich/vampire reward IDs through a compatibility adapter or a documented content conversion.
6. Update score/status, race lists, character creation, help, and relevant item messages. Humans with these destinies should still be recognizable as liches or vampires where appropriate.
7. Add staff inspect/repair commands with bounded XP changes, validation, and audit logging.

Acceptance: a level 30 player can understand, select, and progress a destiny; old quests cannot silently alter race/classes/XP; staff can diagnose state without editing saves manually.

## Phase 6 — Existing-player migration

Work in progress: the authenticated login path converts a legacy Lich or Vampire to the campaign human race, removes the corresponding racial feat assignments, awards 42,000 XP and two study ability-score boosts, and notifies the player after a checked save. A persisted grant marker also gives the boosts once to characters converted before that grant existed. A MySQL journal retains the exact pre-conversion pfile, commits the destination state and receipt atomically, and marks completion after the save; retries verify the original bytes and can acknowledge an interrupted save. Recognized legacy cooldown events are mapped into durable destiny timers, including abilities still locked at rank 3. The read-only inventory in `tools/epic_destiny_migration_scan.py` inspects indexed pfiles, including omitted default fields, but is not an online lock or SQL audit. The separately deployed journal schema is `sql/20261128_epic_destiny_v002_migration.sql`.

The user selected login-time migration rather than a batch conversion. Backups are the agreed rollback method. Identifiable legacy Vampire summons retain their saved remaining timer, capped at 180 seconds for children of the night and 600 seconds for spawn. Before restoring a summon, its capped absolute expiry is persisted in the existing pet row. A crash, restart or subsequent pet save cannot extend that deadline. Unrecorded time before the first claim cannot be reconstructed from an old relative timer. Any wolf or bat form ends during Vampire conversion, including an indistinguishable druid or polymorph form, as requested. Lich events are now saved; when an old Lich or Vampire cooldown is missing, conversion conservatively starts a one-mud-day (1,800 real seconds) recovery because its prior use cannot be reconstructed. Observed longer events retain their later expiry. Isolated native acceptance runs actual player-file loading, login-state handling, checked saves and MariaDB journal recovery using anonymized copies of indexed legacy characters, and tests the native pet loader across process restarts. It does not represent a full live-server boot or network authentication test. The original pfile in the journal alone is not a complete rollback after the character has made further progress.

Prerequisites: the two undead destinies, identity audit, persistence, quest replacement, and required UI are complete and tested. Do not migrate into partially implemented ability tables.

1. Build a dry-run scanner for offline and online player data. Report affected characters, level, legacy race, proposed human race, destination destiny, XP head start, and benefit changes.
2. Take recoverable backups and produce an explicit migration report. Resolve conflicting existing destiny state rather than overwriting it.
3. Use the versioned migration routine on authenticated login after duplicate-session checks. Do not modify logged-in characters through an offline tool.
4. Set the base race to campaign-appropriate human, assign the matching destiny, and grant the cumulative XP head start of 42,000 once (level 3). Grant the resulting levels and validate mandatory choices.
5. On login, subtract each racial feat assignment from its saved rank, without going below zero. Preserve other ranks, classes, ordinary XP, equipment, alignment, and other progression. Grant two study ability-score boosts once and preserve them through a full character respec.
6. Recompute derived values and clamp current resources to new maxima without healing. Do not call the old transformation quest or full class respec paths.
7. Persist race, destiny state, and migration marker together. A failed write must leave a recoverable old state; rerunning must never duplicate XP or bonuses.
8. Compare post-migration saves with the report and deliver a player-facing explanation of progression and changed abilities.

Acceptance: dry run makes no changes; interruption and rerun are safe; affected players are accounted for and notified. Existing backups provide rollback.

## Phase 7 — Remaining destinies in reviewable batches

Implement each full ten-level path, its choices, help, and tests before marking it available.

| Batch | Destinies | Main focus |
|---|---|---|
| A | Eternal Champion, Divine Exemplar | Martial integration, group auras, divine choices, survival effects. |
| B | Archmage, Ascendant Mind | Casting variants, psionic resources, disruption, spell resistance, mental protections. |
| C | Primal Sovereign, Legendary Trickster | Forms, companions, mobility, precision damage, resisted-control fallback value. |
| D | Master of Creation, Eternal Seeker | Equipment-dependent effects, curated choices, cross-build alternatives. |
| E | Death Knight (proposed) | Undead martial identity, weapon and unarmed combat, fear, defensive powers, and bounded death prevention. |

Batch A is implemented and enabled: Eternal Champion and Divine Exemplar have their ten milestones, branch choices, help and regression coverage. Champion Signature Strike uses the native hit path for weapon and unarmed attacks; its level-10 survival reaction commits the cooldown before preventing damage. Divine Invocation, group auras, Intervention and Avatar use existing combat, healing and effect adapters. Patron energy choices survive respecs away and back, including recovery of older saved active Divine records. See [Phase 7A](EPIC_DESTINY_PHASE_7A.md) for implementation and verification. Phase 6 production migration validation remains separate.

Native combat integration scopes martial attack, flat damage and weapon-percentage bonuses to weapon and unarmed attacks rather than psionic, blast, evolution or ranged-touch attacks. Trickster invisibility ends on dispatched hostile control spells even if no damage packet is produced; rejected casts leave it intact.

Creation's Device focus recognizes held or wielded wands, magic staves, quarterstaffs, spellbooks and instruments, including the offhand weapon slot; unrelated held objects do not qualify. The shared effects regression covers passive milestone boundaries for Primal, Trickster, Mind and Creation, plus focus removal and cooldown retention.

Native Eldritch Blast shapes and criticals retain the original cast context for destiny damage, DC, penetration and spell-save handling. Tests cover innate-resolution blast damage and saves, while excluding nested and scripted casts from ordinary-cast bonuses.

Generic destiny damage checks native spell resistance and golem magic immunity before its save and damage; penetration uses a d20 plus capped character level and does not apply ordinary-cast bonuses. A resisted valid use still consumes its cooldown. Per-target checks apply to Primal area damage.

Primal milestone tests now cover all three aspects, the solitary bond, recovery, movement, Guardian and Avatar; native tests cover Beast strikes, Earth saves/knockdown, Storm damage and an ordinary selected-element cast. Companion tests exercise repeated native stat rebuilds and ownership changes. Earth knockdown respects native ward, immovable, incorporeal, swarm and no-bash protections while retaining damage. Storm Avatar also enhances audited directly activated monk elemental techniques, alchemist bombs and chimeric breath, sorcerer elemental ray, elemental blast and Thunderbolt, cleric elemental domain powers, and dragonborn, dragon-form and evolution breath, excluding nested attacks, spells, scripted commands, reactions, automatic chain bombs and NPC summons. Other inspected sources are environmental damage, retaliation, item or automatic procs, epic effects, traps, and NPC or summoned attacks, and remain excluded.

Fixed-DC destiny saves do not consume Persistent Spell, trigger its reroll, or invoke the spell-only Overwhelm, Mental Backlash and Eater of Magic effects. Primal poison/disease save resistance also recognizes the native Eyebite disease effect. Death Knight Dread tests cover the independent fear and fallback saves.

Ascendant Mind, Primal Sovereign, Legendary Trickster, Master of Creation and Eternal Seeker are independently enabled with their ten milestones and choices; see [Ascendant Mind](EPIC_DESTINY_ASCENDANT_MIND.md), [Primal Sovereign](EPIC_DESTINY_PRIMAL_SOVEREIGN.md), [Legendary Trickster](EPIC_DESTINY_LEGENDARY_TRICKSTER.md), [Master of Creation](EPIC_DESTINY_MASTER_OF_CREATION.md), and [Eternal Seeker](EPIC_DESTINY_ETERNAL_SEEKER.md). Archmage is enabled, including its crash-recoverable spell-slot branch. Subsequent work adds Archmage PSP capacity, Primal strikes and Storm effects, Trickster strikes, sneak dice and invisibility, and Creation Bomb. Primal's companion choice binds a named eligible owned companion by its saved UUID; its HP and natural-armor bonuses follow live eligibility. Divine Mysteries, Archmage school and Seeker Arcana bonuses suspend when their casting prerequisites are lost. The spell-slot branch checks native class and circle availability, journals acquisition, and reconciles native recovery and respec state; see [Archmage implementation](EPIC_DESTINY_ARCHMAGE.md). Batch E has a separately gated catalog ID, alignment-aware undead identity, defensive passives, Dread Command/Grave Ward, Aura of Dread, negative-energy attack packets and a lethal-hit reaction. Primal and Death Knight area powers can select eligible room targets without an existing opponent and reject an empty or protected room before spending their cooldown. Alignment changes through the native setter, account purchases, staff commands and DG scripts immediately reconcile cached maximum HP without refilling current HP and remove owned effects on loss of eligibility; the one-second destiny pulse provides a fallback. The reaction excludes DG-triggered commands and casts and recognizes native attack/cast contexts, committed direct destiny damage, and audited direct-damage combat skills, including melee strikes, elemental monk attacks, abyssal claws and bombs, as well as fire, cold, lightning and acid cleric domain attacks and dragonborn, dragon, draconic bloodline and chimeric breath weapons, and hostile radiant aura damage. Hostile area powers can trigger the reaction even if attacker and defender are engaged with different opponents. Native acceptance covers Death Knight milestone boundaries, martial-only attack bonuses, resistances, defensive wards, and alignment changes during SQL uncertainty. Hostile destiny targeting checks native player and pet-owner PvP consent before committing a cooldown, including area powers. Native hostile damage and execution paths have been audited, with alignment, equipment, immunity, PvP and survival-order acceptance coverage. Deploy the repeatable Death Knight release help migration with the enabled path. See [Death Knight implementation status](EPIC_DESTINY_DEATH_KNIGHT.md).

Check actual class coverage, including summoners, bards, artificers, alchemists, monks, dragon-themed classes, and multiclass builds. General eligibility alone does not establish that a path is useful to a class.

The shared-effects acceptance suite now checks class-independent milestone
alternatives for Mind, Primal, Trickster, Creation, Seeker, and Death Knight
at destiny levels 1, 6, and 10 across eleven martial, caster, pet, and hybrid
classes plus a warrior/wizard multiclass. This checks passive benefits and
eligibility; native actions, other multiclass interactions, and balance still
require their separate coverage.

Archmage's PSP reserve adds its full 30 capacity after the native PSP cap,
without refilling current PSP. Selection warns when the current build has no
eligible casting option. The path and its class-slot branch remain staged.
Archmage and Death Knight spell-save defenses also recognize item and device
spell casts, while innate and fixed-DC destiny effects remain separate.
Player help for Mind, Primal, Trickster, Creation and Seeker is supplied in
`sql/20261130_epic_destiny_paths_help.sql`, pending help deployment.

Acceptance per destiny: ten working significant rewards; valid alternatives for its intended builds; no unimplemented selectable branch; no unbounded resource, action, summon, or survival loops.

### Proposed Death Knight destiny

Death Knight is an evil undead martial path: an armored champion sustained by a dark oath, focused on direct combat, dread, and resilience. It is distinct from the Lich's spellcasting and Vampire's feeding and forms. Its initial balance targets are recorded below and in the phase 0 specification. It is enabled in the catalog; its implementation notes describe the acceptance coverage and help deployment.

**Eligibility and identity:** An evil level-30 player may select the path at destiny level 0; no class, deity, quest, or specific weapon is required. At destiny level 1, the character gains undead identity through the shared identity system while retaining their base race, classes, and independently earned abilities. Apply native undead healing, targeting, detection, equipment, and other consequences consistently; do not inherit Lich or Vampire packages, sunlight/water weaknesses, or racial stat adjustments. Alignment changes away from evil suspend Death Knight powers and undead identity until eligibility is restored or the character changes destiny; preserve XP, choices, and cooldowns. Confirm this transition handles equipment and active effects safely. Legacy NPC death knights remain unchanged.

**Shared rules:** Use the existing destiny XP schedule and even-level epic feat points. Unless otherwise specified, activations use one standard action, spend their listed cooldown on a legal attempt, and persist cooldowns across logout, restart, death, and destiny respec. A failed target or action validation spends nothing. Hostile abilities obey normal combat, PvP, room, immunity, and protected-target rules. Saving throws use the shared destiny DC, `10 + floor(C/2) + M`, where C is character level capped at 30 and M is the greatest permanent unbuffed ability modifier (minimum 0), snapshotted at activation, and the native save and immunity machinery. Damage is negative energy and follows native resistance, immunity, and undead interaction rules; it never heals a hostile target. Passive bonuses use the stated bonus type and do not stack with another bonus of the same type. Timed effects are destiny-owned, do not stack with themselves, and are removed on suspension or respec without removing unrelated effects.

| Level | Ability | Proposed effect |
|---|---|---|
| 1 | **Oath of the Death Knight** | Gain undead identity, +2 insight bonus to weapon and unarmed attack rolls, and +4 negative-energy damage on each successful weapon or unarmed attack, once per native attack. The damage is separate from weapon damage and does not create an extra attack. |
| 2 | **Grave-Forged Body** | Gain +100 maximum HP and DR 5/— using native damage-reduction stacking. Recalculation changes maximum HP without healing or refilling current HP. |
| 3 | **Death Strike** | Make one legal native weapon or unarmed strike with +40 negative-energy damage on a hit; misses still consume the attempt. Cooldown 30 seconds. Use ordinary attack, reach, and damage rules. |
| 4 | **Aura of Dread** | Frighten eligible hostile creatures in the room for 12 seconds; a Will save negates the fear. Cooldown 120 seconds. Check each target independently and honor native fear immunity, PvP and area-target exclusions. No repeated saves or automatic pulses. |
| 5 | **Unholy Bulwark** | Gain +4 resistance bonus to saves against spells and +10 resistance to cold and fire. Use the native spell-save context and energy-resistance rules; these bonuses do not grant immunity. |
| 6 | **Improved Death Strike** | Death Strike's bonus becomes 70 negative-energy damage. On a hit, regain HP equal to half the bonus damage actually dealt, capped at 35 and maximum HP. Immune targets and misses provide no healing; cooldown remains 30 seconds. |
| 7 | **Dread Command** | Activate a 60-second personal battle aura granting +4 insight AC and +4 insight weapon/unarmed damage. Cooldown 180 seconds. This grants no follower, charm, or group-wide effect. |
| 8 | **Grave Ward** | Activate a 60-second ward granting DR 10/— and 100 temporary HP; the ward's DR replaces, rather than adds to, Grave-Forged Body's DR. Cooldown 300 seconds. Temporary HP cannot be healed, refreshed by recalculation, or retained after the ward ends. |
| 9 | **Tyrant's Presence** | Aura of Dread lasts 18 seconds and its cooldown becomes 90 seconds. Against a target that saves against fear or is fear-immune, apply a separate −2 penalty to attack rolls for 12 seconds if it fails a Will save against this penalty; mind-affecting immunity still prevents it. No effect applies twice from one activation. |
| 10 | **Deathless Champion** | Once per 600 seconds, a hostile lethal hit that would otherwise kill the Death Knight instead leaves them at 1 HP and activates Grave Ward for 30 seconds with up to 100 temporary HP. This consumes the capstone cooldown and does not refresh the separately tracked Grave Ward cooldown. It does not prevent environmental, self-inflicted, scripted, or administrative death. Use the existing survival ordering, consume at most one survival effect per hit, and persist the cooldown before granting survival. |

**Implementation and acceptance:** Allocate new stable catalog and ability IDs without renumbering the original ten, and extend any bounded arrays, validation, persistence codecs, selection gates, respec and staff interfaces. Audit undead identity and alignment transitions, native damage types and saves, action handling, temporary HP, and survival-effect ordering before selecting adapters; add a narrowly scoped adapter where none exists. Keep the path unavailable until all ten abilities and their player help are complete. Test level boundaries, non-caster and unarmed builds, target immunities and PvP exclusions, save outcomes, alignment suspension, identity and equipment changes, cooldown persistence, respec, temporary HP, lethal-hit ordering, and existing Lich/Vampire behavior. Compare its sustained damage, burst and survival with Eternal Champion and the undead paths in phase 8.

## Phase 8 — Balance and release

1. Compare representative level 30 builds at destiny levels 0, 1, 5, and 10, with controlled gear and existing epic feats/perks.
2. Measure sustained and burst damage, healing, effective survival, control uptime, resource recovery, and group impact. Include targets immune to common control and relevant PvP cases.
3. Test all alignment categories and supported campaign configurations. Distinguish viable coverage from equal benefits in every encounter.
4. Compare legacy undead builds before and after migration at the selected head-start level.
5. Tune completion weights against measured active time while preserving the agreed daily ceiling and calendar schedule. Tune ability values against the power budget. Update specification and help with every rule change; never silently rescale thresholds for existing progress.
6. Roll out through a test environment first. Keep enrollment, earning, activations, and migration controllable for release; disabling a feature must preserve saved progress and not strand transformed players in an inconsistent state.
7. Publish final help, migration notes, staff procedures, and rollback steps. Monitor award rates, milestone choices, errors, and outlier combat outcomes.

## Verification plan

- **Core rules:** threshold boundaries, zero/max XP, multi-level awards, overflow, malformed saves, missing choices, eligibility, and cap behavior.
- **Awards:** every enabled category, rejected/trivial/reversed completions, group participation, category overlap, rounding and batch splitting, replay/retry handling, independence from normal XP/skill caps/legendary rewards, and no bonuses exceeding daily limits.
- **Daily caps and pacing:** partial awards at both ceilings, category exhaustion followed by another category, global exhaustion, offline rollover, restart/copyover, late events, reset-boundary retries, clock rollback, configuration changes, migration exceptions, and a simulated 385-day full-cap progression.
- **Activity integration:** successful and failed crafting, all harvesting paths, mission turn-ins, hunts and bounties with shared kill hooks, expedition participation, and delivery ownership. Test actual completion adapters, not only synthetic XP calls.
- **Persistence:** old/new saves, checked-save failures, reconnect, restart, copyover, cooldown expiry, active effects, and respec interactions.
- **Abilities:** real combat/stat adapters, actions/costs, saves/immunities, PvP checks, room restrictions, stacking, companion ownership, and no extra follower slots.
- **Migration:** untouched non-undead characters, both old races, below-30 cases, already-migrated files, conflicting state, independent feat ownership, interrupted saves, and restore from backup.
- **Builds:** both supported build systems and relevant campaign variants. Use disposable player files/databases for destructive test cases.

## Recommended implementation order

Phases 0–5 are complete. Phase 6 has isolated native login-state and recovery acceptance; live deployment and a full server/network smoke test are separate. Phase 7A enables Champion and Divine Exemplar; Ascendant Mind, Primal Sovereign, Legendary Trickster, Master of Creation and Eternal Seeker are independently enabled. Keep other paths staged until their phase 7 abilities are complete, then perform the final balance and release pass. Development gates may stage availability, but the intended completed release includes all ten original destinies and Death Knight.

The foundation now contains stable IDs, validated state, XP threshold/cap logic, checked saves, activity hooks, MySQL receipts/timers, progress display and study bonus feats, with focused tests. Legacy characters convert on their first authenticated login after the new code is deployed.
