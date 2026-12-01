# Epic Destiny Phase 5 — Acquisition and player interface

Implemented `epic_destiny_ui.c`, its public header, and the complete milestone preview catalog in `epic_destiny_catalog.c`. The interface uses the existing progression, MySQL transaction, respec-provenance and ability adapters.

## Player commands

| Command | Behavior |
|---|---|
| `destiny`, `destiny status`, `destiny progress` | Current path/level/XP, next milestone, UTC daily allowance, study feat points, pending/selected branches and recovery times. |
| `destiny list` | All eleven stable IDs/aliases and current rollout availability. |
| `destiny inspect <id\|alias>` | Each path's ten rewards, cumulative XP, action/cooldown/duration, prerequisites, costs and numbered branches. Omit the path to inspect the current one. |
| `destiny select <id\|alias> [positive\|negative] [confirm]` | Review enrollment and explicitly confirm it; starts at level 0 and zero destiny XP. |
| `destiny choice <level> [branch] [detail] [confirm]` | Show numbered choices, preview a selection, then confirm. Existing choices cannot be overwritten. |
| `destiny use ...` | Existing shared/undead ability adapters and cooldown displays. |
| `destiny respec <id\|alias> [positive\|negative] [confirm]` | Existing independent respec, now sharing strict path parsing and rollout availability. |
| `destiny recover` | Recover the authoritative SQL snapshot and complete its character checkpoint without replaying an activation or refunding daily allowance. |

Selection requires an idle playing level-30 PC with valid/recovered state. Lich additionally requires evil alignment. Existing racial lich/vampire PCs await migration rather than being double-enrolled. No gold, ordinary XP, class level, alignment, feat or base-race reset is performed. Selection and branch confirmation revalidate the current character and storage state; confirmation does not rely on a saved timer or stale preview token.

Known/prepared spell prerequisites consult the character's actual class spell lists and native minimum-level check. Grave Scholar requires Necromancy access. The catalog also exposes the required branch/detail IDs for the staged paths. Missing required choices suppress their own benefits without blocking earning or unrelated milestones.

## Rollout

All eleven paths can be inspected. Lich and Vampire use `EPIC_DESTINY_UNDEAD_ENABLED`; Champion and Divine use `EPIC_DESTINY_PHASE_7A_ENABLED`; Mind, Primal, Trickster, Creation and Seeker each have their own enabled-by-default gate. Archmage has its own enabled-by-default gate and Death Knight has its own enabled-by-default gate. New selection and respec destinations respect these gates. Existing staged progress remains readable, and an existing path can be independently reset without forcing a switch. No current character is automatically enrolled.

## Commit and recovery

Before a confirmed mutation, the existing character state must checkpoint successfully. The prepared selection/choice/grant then commits through the existing MySQL revision and receipt transaction, followed by a character checkpoint and derived-value rebuild. Maximum-resource changes never heal the character. Cooldowns, feeding history and daily usage remain in MySQL; this phase introduces no temporal pfile fields or new gameplay schema.

If a post-commit checkpoint fails, the committed SQL state remains recoverable and destiny benefits are suppressed until recovery/checkpoint succeeds. Retrying selection or choice cannot duplicate the committed change. A rejected transaction applies no new selection/choice; an uncertain transaction must recover its stored result. `destiny recover` clears storage uncertainty only after a successful authoritative restore, and retains failure protection if checkpointing still fails.

The independent respec ledger continues to remove only destiny-funded feat ranks and refund their entitlement. Switching paths removes half of destiny XP, rounding remaining XP down; destiny level and available feat points are recalculated. Daily usage and cooldowns remain intact. A five-minute, single-use confirmation code is required.

## Legacy quest and race compatibility

Both transformation routes were replaced:

- Autoquest `race_reward` values 45/46 now offer Lich/Vampire destiny guidance and point to explicit selection.
- The legacy hardcoded `LICH_QUEST` kit reward uses the same offer adapter.

Offers preserve ordinary quest rewards and do not grant destiny XP, automatically select/switch a path, alter race/classes/alignment, reset ordinary XP, or run migration. There is no new quest prerequisite for ordinary enrollment: version 1 enrollment remains level 30, with Lich's evil-alignment requirement. Already-enrolled players are directed to independent respec. Unsupported positive legacy reward IDs emit a diagnostic rather than changing a race.

QEDIT retains the old numeric storage field so existing world files remain readable, but labels it a destiny offer, previews its meaning, and strictly accepts only Lich/Vampire IDs or -1. Quest reward JSON and builder detail output describe the new behavior.

Text and web creation menus, direct selection and race confirmation exclude new racial lich/vampire characters. Account XP menus no longer sell those race unlocks; historical account unlock records remain intact and are labeled legacy. Race registrations, NPC/subrace data and existing-player decoding are preserved. Explicit race information redirects to the destiny table.

Classic and enhanced score displays show destiny separately from race. Ordinary wear now checks Lich/Vampire-specific restrictions against transformation identity; incompatible worn items move safely to inventory on confirmed changes or the heartbeat, with an explanatory message. NPC equipment behavior is unchanged. Gear checks are exempt during temporary pfile serialization.

## Staff diagnostics and bounded repairs

`destiny admin <online PC> inspect` requires immortal level and reports validation, progress, sequence, SQL revision/uncertainty, checkpoint status, every choice and cooldown. It does not send a status report to the inspected player or mutate state.

Implementor-level staff can change an idle, lower-level online PC with an explicit reason code and confirmation:

- `grant <1..70000> <reason-code> [confirm]`: a bounded positive XP correction, never exceeding 385000, with no change to daily usage.
- `clear-choices all <reason-code> [confirm]`: clear branch/companion selections while retaining XP, purchased feats, daily usage and cooldowns.

Each change records an intent/result in existing staff audit logs and a durable MySQL receipt containing the staff ID, sequence and XP delta. No offline pfile editing, arbitrary field replacement or XP reduction command is introduced. Corrupt/conflicting state fails validation instead of being silently overwritten; authoritative recovery and the phase-6 report address those cases.

## Help and validation

Player help is in `lib/text/help/epic_destiny.hlp`. The idempotent `sql/20261127_epic_destiny_help.sql` installs the manual and replaces legacy race guidance through the normal help migration process. It was verified only in an isolated database; no live database/server/player save was changed.

Passing checks:

- `tests/run_epic_destiny_effects.py`: sanitized production UI/shared/undead/player/MySQL modules; path previews, strict command parsing, eligibility, preview vs confirmation, staged paths, rejected transactions, post-commit save failure/recovery, repeated confirmation, branch prerequisites, bounded/authorized staff changes, quest state preservation, item revalidation and respec preservation of daily usage/cooldowns.
- `tests/run_epic_destiny_acquisition.py`: extracted native race availability and QEDIT parsing; real MySQL help installation, idempotence and exact manual content; audit of both removed destructive quest routes.
- Destiny core, SQL and activity-runtime suites; account bonuses, web character creation, creation help, quest returns and quest JSON regressions.
- Native spell-batch DR, undead spell routing, Practiced Spellcaster and throwing combat regressions.
- Native CMake and Autotools builds.

`tests/run_race_registration.py` still fails its existing unlock-cost assertion for an unrelated advanced race. The same test fails against the unchanged `HEAD:src/race.c`; this phase does not change those costs. The web creation fixture was refreshed for existing religion pending-state fields so its production menu checks could run.

Next: phase 6 dry-run migration, backups, source-aware legacy conversion and guarded recovery. No migration has been performed by this phase.
