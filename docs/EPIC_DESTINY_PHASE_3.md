# Epic Destiny Phase 3 — Shared ability integration

Shared rules and production integrations are implemented in `epic_destiny_effects.c` and `epic_destiny_commands.c`. No complete destiny path is released by this phase. Acquisition and choice commands remain phase 5; undead identity and its signature powers remain phase 4; completing the other eight paths remains phase 7. Unenrolled players and NPC races retain their existing behavior.

## Derived benefits

The central queries read validated player progress and explicit catalog choices. Phase 4 corrected eligibility so earned benefits survive ordinary character-level loss; enrollment and activity earning still require level 30. They do not grant feat ranks, change class levels, or increment saved base attributes. Missing required choices suppress their own branch benefits. Query results disappear when eligibility changes; maximum HP is recomputed through the native calculation on milestone gains, recovery, equipment changes and respec, without healing.

| Benefit | Native integration / stacking |
| --- | --- |
| Maximum HP | `calculate_max_hp`; additive derived source, recomputed rather than accumulated. |
| Attack / weapon damage | Native attack and damage calculations; weapon/unarmed contexts, excluding blast/ray rolls. No new attack chain. |
| AC | Native typed AC array; insight/natural armor/deflection compete with existing positive values, penalties remain; dodge stacks and observes the native Dexterity restriction. Touch AC retains its native exclusions. |
| Saves | Native save calculation and effect context; resistance and insight use native typed increments. Context bonuses replace the weaker destiny value instead of being counted twice. Existing Mental Bastion competes with destiny insight. |
| Skills | Native competence maximum in `compute_ability_full`; no ranks or class skills are written. |
| Maneuver defense | Native CMD and legacy trip/countertrip checks; bounded insight defense for trip/grapple, not general maneuver immunity. |
| Physical DR | A candidate in the existing bypass-aware DR selection. Subtract already applicable legacy flat DR from the destiny candidate so the final result is the stronger applicable layer, not both full layers added. Native finite pools and bypasses retain their behavior. |
| Walking costs | Percentage reduction with upward rounding and minimum 1; excludes mounted movement and does not change command speed or terrain access. |
| Spell DC / penetration | Scoped to the active first-depth ordinary class cast and its native school; excludes items, epic spells, nested casts and reactions. |
| Spell damage / healing | One percentage at native enhancement/restoration boundaries; use the highest applicable destiny percentage, not successive multiplications. Fixed destiny heals do not enter this ordinary-cast hook. |
| Weapon percentage | Native ordinary hit calculation before mitigation; does not multiply the separate legendary Flat Force packet. |
| Temporary HP | One finite destiny pool per recipient, independent of real/max HP; only a greater pool replaces it. The native damage packet absorbs it once, after existing temporary-HP selection. |

Shared profiles cover the applicable martial, divine, casting, skill, discovery, solitary primal and equipment-focus bonuses from the phase-0 tables. Native companion nomination checks reuse the master/charm relationship, supported class companion categories and the existing stable pet UUID. A shared hostile-target adapter reuses native legal targeting, party/owner PvP protection, protected/mission NPC checks, peaceful rooms, visibility and optional melee formation/reach. Companion trait application, attacks, control effects, energy defenses, survival reactions and the remaining path-specific mechanics are completed in phases 4 and 7.

## Activations available to enrolled test characters

`destiny use` lists the current path's implemented shared activations and recovery time. `destiny use <milestone level> [grouped player]` invokes one. Catalog choices must already exist; this command does not enroll a player or choose a branch.

| Path | Shared activations |
| --- | --- |
| Eternal Champion | 8: Last Stand. |
| Divine Exemplar | 3: Protection/Restoration Invocation; 5: all Aura variants; 8: Intervention; 10: Protection/Judgment Avatar. |
| Archmage | 3: Surge; 4: Wellspring alternative; 8: Refuge; 10: Apotheosis. |
| Primal Sovereign | 4: Recovery; 8: Guardian; 10: Beast/Earth Avatar. |
| Legendary Trickster | 4: Escape Artist; 8: Uncanny Survival. |
| Ascendant Mind | 5: either recovery alternative; 8: Barrier; 10: Transcendent Mind. |
| Master of Creation | 3: Salve/Ward; 6: Repairs; 7: Shared Ingenuity; 10: Opus. |
| Eternal Seeker | 3: first Mend/Shelter technique with level-6/Perfect Technique upgrades; 5: recovery alternatives; 8: all Prepared for Anything variants. |

Unsupported milestone/branch combinations are rejected before spending anything. Listed activations use the table's action, cooldown, duration and upgrade values. Entirely wasted direct resource restorations and pure ward uses are rejected. Divine activations require the stored, valid current patron; permanent defenses remain if that patron changes. Healing uses native restoration and restrictions, caps at missing resources, and does not create resources beyond the specified restore.

Friendly targets are visible, living, same-room grouped playing PCs; self is allowed. A group effect includes its source and at most five other PCs selected by stable player ID, independent of room-list order. NPC followers do not multiply group coverage. Restoration Aura ticks at seconds 6, 12, 18, 24 and 30 through the existing one-second heartbeat, using the tier snapshotted at activation. Mobile Seeker uses normal flee rules and can fail.

## Commit and failure policy

1. Flush/recover pending SQL state; validate eligibility, branch, target, useful effect, cooldown and native action availability.
2. Prepare a fresh monotonic sequence and absolute cooldown expiration. Commit through the existing MySQL revision/receipt transaction.
3. Only a confirmed new commit spends the native standard/swift action and applies the effect. Duplicate receipts never fire again.
4. A rejected transaction applies no effect or action. An uncertain commit applies no effect and forces SQL recovery; if the cooldown actually committed, it remains spent. After a confirmed commit there is no refund for a resisted effect, failed native flee or interrupted transient effect. Recovery never replays an activation.

Timers remain exclusively in the existing MySQL destiny state. No extra schema migration is needed beyond the phase-2 five-table migration. Pfiles retain progress and feat provenance as before.

## Temporary lifecycle

Destiny effects use native `affected_type` records with a reserved spell marker, permanent source-player identity, milestone, absolute expiry, finite pool and snapshotted tier/variant. Ordinary buffs are not removed by destiny cleanup. Pool and buff records are separate so replacing a ward does not strip its associated DR or other benefits.

The heartbeat expires effects, validates their source and performs bounded Aura ticks. Queries reject expired or invalid-source records even before the next heartbeat. Disconnect, death, extraction and either respec cancel destiny-created effects, including group effects owned by that character. The actual pfile affect writer excludes destiny markers; reconnect, copyover and restart cannot restore a temporary pool or replay an activation. Cooldowns persist and run offline. Removing focus equipment immediately ends Opus, including a weapon-to-unarmed transition; putting it back does not restart the window. Normal pfile serialization's temporary unequip is exempt.

## Validation

- `python3 tests/run_epic_destiny.py`: activation preparation, exact cooldown boundary, invalid/locked choices, overflow, immutable preparation and existing progression rules.
- `python3 tests/run_epic_destiny_effects.py`: production effects/commands/player/SQL modules with sanitizers and disposable MariaDB. Includes extracted native typed stacking, legal-target validation and pfile affect writing; repeated activation, rejected transaction, outage/recovery, expiry, finite-pool replacement, unchanged ordinary buffs, stable six-player group limit, Aura ticks, companion ownership, focus removal, casting isolation, maneuver scope and movement rounding.
- Existing destiny SQL/runtime suites and native spell-batch DR, undead routing, throwing-combat and Practiced Spellcaster regressions.
- Native CMake and Autotools builds.

The larger legendary regression runner is independently blocked before its gameplay tests: its object-codec fixture omits the existing `select_saved_pet_objects` helper. Its later transaction fixture also defines `MIN` twice. These harness issues do not originate in the shared destiny modules; no unrelated production changes were made to address them.
