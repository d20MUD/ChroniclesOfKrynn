# Epic Destiny Phase 4 — Undead paths and identity

Implemented the complete Lich and Vampire milestone tables from the [version 1 specification](EPIC_DESTINY_PHASE_0_SPECIFICATION.md), using the shared effects and MySQL activation APIs. Acquisition and legacy-player migration remain phases 5 and 6; this phase does not enroll or convert existing characters.

## Identity and rollout

`src/epic_destiny_undead.h` provides milestone-aware identity and effective feats. `EPIC_DESTINY_UNDEAD_ENABLED` is the build-time rollout switch (default 1; build with `-DEPIC_DESTINY_UNDEAD_ENABLED=0` to disable the new paths). Base race remains unchanged. Undead targeting, healing, detection and equipment restrictions recognize an enrolled destiny even in another form or disguise. NPC racial/subrace behavior and legacy race decoding remain intact. Legacy lich/vampire player bases are excluded from new derived packages until phase 6 converts them, preventing double compensation.

Attributes are derived during native affect recalculation; purchased feats and saved base attributes are untouched. Only unlocked milestone traits are granted. Ordinary character-level loss retains earned destiny benefits, with scaling capped at character level 30; activity earning still requires level 30. Native legacy skill, unarmed, resistance, DR and rejuvenation consumers are separated from the new paths to prevent early or duplicate grants.

## Implemented milestones

| Level | Lich | Vampire |
|---|---|---|
| 1 | Identity, attributes, HP, ultravision, skills and Acrobatics class skill | Identity, attributes, HP, skills, feeding and native weaknesses |
| 2 | Touch, unarmed proficiency, damage floor and bonus | Bounded Blood Drain window, damage/healing and CON drain |
| 3 | Natural armor and DR | Natural armor, magic-and-silver DR, energy resistance and fast healing |
| 4 | Dread with native fear save and flee | Native wolf/bat forms and Climb bonus |
| 5 | SR floor and Touch upgrade | Native Children of the Night templates and follower limits |
| 6 | SQL-backed lethal-hit Rejuvenation | NPC gaze domination with native immunities and follower checks |
| 7 | Grave Scholar/Death's Hand branches | Native slam negative-level rider and Blood Drain upgrade |
| 8 | DR upgrade and cold/electricity immunity | Dismissible gaseous form and fast-healing upgrade |
| 9 | Dread upgrade and resistance saves | Drain-marked NPC corpse spawn and six effective feats |
| 10 | Full-HP Rejuvenation with reduced cooldown | Defensive upgrades and one selected cooldown reduction |

`destiny use <milestone> [target|wolf|bat|return]` activates the new adapters; existing racial command aliases route through the same milestone, legality, action and cooldown checks. `destiny use` displays unlocked activations and recovery times. Noncombat Vampire feeding is `destiny use 1 <target>`: one standard action, six-second recovery, five damage/healing, native feeding legality and clock reduction, without CON damage. The damage can initiate normal combat. Blood Drain's level-2 window requires the current fighting target. Gaseous dismissal costs no action, including when the environment subsequently prevents a new activation.

Lich Touch uses permanent unbuffed attributes plus its destiny adjustments for its explicit native save DC; paralysis is independent of damage. Healing caps at maximum HP. Rejuvenation follows existing survival-effect ordering and does not restore movement or PSP. Vampire DR requires both native magic and silver bypass properties. Vampire defensive, skill and regeneration benefits retain sunlight/running-water suppression; native cloak and recently-dead/respec weakness handling remain intact.

## Persistence and lifecycle

Cooldown expirations and feeding history use the existing MySQL destiny state and revision checks. Every activation commits before spending its action or applying effects. Failed or uncertain commits cannot replay the power. No additional SQL migration is required beyond the phase-2 schema.

Active windows, debuffs, forms and summons are deliberately transient: they are cancelled on disconnect, death, extraction or respec, never restored after restart, and therefore introduce no persistent timer outside MySQL. Native affect records carry source-player and milestone ownership; the shared heartbeat removes expired or invalid-source records, and domination removal unlinks its follower. Destiny affects and form fields are excluded from pfiles, and summons are excluded from native pet snapshots. Persistent cooldowns continue offline and remain spent when a transient effect ends.

Blood Drain and regeneration tick at most once per six seconds, with no offline catch-up. Drain requires the same legal target and environment, bounds effective CON at one, and cannot overheal. The negative-level rider keeps ordinary negative levels and caps the destiny contribution at one per target. Forms reuse native statistics and restrictions without repeated transformation healing. Minions reuse native prototypes/scaling and follower limits, have finite lifetimes, and are purged when their owner is no longer valid.

## Verification

- `python3 tests/run_epic_destiny_effects.py`: production shared/undead modules and isolated real MariaDB under AddressSanitizer/UBSan; all ten milestone boundaries, identity through disguise, character-level loss, legacy-base exclusion, Touch and branches, lethal recovery without resource restoration, SQL outage/cooldowns, DR conjunction, environmental suppression, blood cadence/CON bounds, negative-level provenance, native-affect serialization, domination/fear/paralysis expiry, form cancellation, gaseous dismissal, summon expiry and player-corpse rejection.
- Destiny core, MySQL and activity-runtime suites pass.
- Native spell-batch DR, undead spell routing, Practiced Spellcaster and throwing-combat regressions pass.
- Native CMake and Autotools builds pass.

The focused harness uses deterministic outer engine services, with extracted native typed stacking, target legality and pfile affect writing. Native saves, world templates and complete multiplayer gameplay still require integration playtesting and the phase-8 balance pass. No live database, running server or existing player save was changed.
