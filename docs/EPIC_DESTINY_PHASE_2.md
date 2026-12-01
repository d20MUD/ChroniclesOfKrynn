# Epic Destiny Phase 2 — Activity XP and progression

Complete, including the additional free epic feat at levels 2, 4, 6, 8 and 10. Enrollment, branch-selection commands, combat powers and legacy race conversion remain later phases; current unenrolled players receive no destiny awards.

## Player behavior

`destiny progress` (also `destiny` / `destiny status`) shows cumulative XP, derived level, next reward, remaining XP/full-cap allowances, daily global/category usage, eligible activities, pending choices, available destiny epic feat points and countdown to 00:00 UTC. Clock rollback never resets the ledger. Award messages report actual credited XP; cap notices are throttled to once per minute.

The daily cap is 1,000, with 250 per category. There are no multipliers or carryover. Thresholds are `3500 * D * (D + 1)`: levels arrive on capped days 7, 21, 42, 70, 105, 147, 196, 252, 315 and 385. Previously uncommitted completions from an earlier UTC day expire; already committed awards recover with their original counters.

| Category | Successful production boundary | Base XP |
|---|---|---|
| Combat | Natural level 25+ mob death, recent useful participation | 10 normal, 25 level 35+ elite, 50 legendary-boss flag |
| Harvesting | New harvesting/butchering success; actual legacy or wilderness material acquisition | 10 per cycle, independent of yield |
| Crafting | New item/ammo/refining/supply-part/golem success; legacy production completion | `min(25, baseline_seconds / 6)`, minimum 6 seconds |
| Bounties | Committed native personal bounty contract receipt | 100 per whole contract |
| Hunts | Native hunt SQL completion succeeds; eligible active group participants | 125 per target per participant |
| Quests/missions | Actual authored quest or procedural mission completion | 50 authored; missions 50/100/150 by difficulty pairs 0–1/2–3/4–5 |
| Expeditions | Committed final personal entitlement | 125 per completed outing |
| Logistics | Claimed supply order, delivery or gathering contract | 50 per whole service |

Crafting snapshots the native baseline before speed reductions. Quantity, bonus yield and happy hour do not multiply destiny XP. New creation uses 60 seconds; ammo 30; refining uses one recipe batch's baseline; legacy creation uses 11 six-second ticks and supply production five ticks. A bulk ammunition job pays once on its first successful output. Reversible resize/reforge/divide/convert operations, failed attempts, crafting ticks, arbitrary storage transfers and abandoned work do not award.

The existing mob registry has no elite flag, so level 35+ is the explicit initial elite rule. Authored quests have no trusted tier field, so they use tier 1. Each authored quest vnum/procedural template pays once per character per UTC day, regardless of repeat difficulty. Exploration and utility categories remain disabled.

## Participation and precedence

The destiny collector runs before the optional clan gate. Normal combat, healing, mitigation, successful relevant support and actual tank hits count; an eligible character must be alive, playing, enrolled at level 30, in the room, in the native eligible party and useful within 60 seconds. Owned companions resolve to their player. Idle, remote, staff-assisted, trivial, protected, owned, charmed, summoned/test victims are excluded. Destiny does not inherit clan membership or account-wide currency deduplication for general activities.

Deaths are attributed per character: Hunts, then Bounties, then Expeditions, then Combat. Bounty/expedition progress suppresses Combat even if the category is capped. Attribution is recorded in SQL before reward dispatch and bound to the native encounter ID. Final native contract/outing events consult retained provenance; a higher-priority terminal death or absent useful participation produces a processed zero-credit receipt. A stable SQL event order distinguishes several deaths in the same second. A hunt pays only after the native hunt completion succeeds. Shared clan payments and the secondary supply-order clan receipt do not pay additional destiny XP. Genuine harvesting, production and later service stages remain distinct activities.

Native clan contracts/expeditions retain their existing membership and currency feature gates; no alternate non-clan contract system is introduced. Combat, harvesting, crafting, personal hunts, quests/missions and ordinary supply orders provide independent alternatives.

## Persistence and deployment

Apply [20261127_epic_destiny_v001.sql](../sql/20261127_epic_destiny_v001.sql) before using this build with player logins. This change supplies the migration; it does not apply it to a running database or restart the game.

- **Pfile:** destiny ID, XP (therefore level), choices, migration metadata and `Dfsp` (spent destiny feat entitlement). Existing ordinary feats and general epic feat points remain in their normal fields.
- **MySQL `epic_destiny_players`:** cooldown expirations, feeding state, UTC daily ledger, job/quest/mission tracking, bounded pending completions and the last committed state snapshot used to recover a lost pfile acknowledgement. Revision compare-and-swap prevents stale saves from replacing newer state.
- **MySQL `epic_destiny_receipts`:** indexed permanent-owner/completion identity, sequence, category, requested/credited amount and original occurrence time. No replay-key eviction or sidecar rewrite.
- **MySQL `epic_destiny_starts`:** eligibility frozen at native contract acceptance/outing start, with a retained denial for below-30 completions; retrying after regaining level 30 cannot reactivate the record.
- **MySQL `epic_destiny_deaths`:** durable native/death identities, eligibility/start/completion timestamps, attribution, normalized award and confirmed-completion marker. Ready unpaid Combat/Hunt events recover in batches.

Full state codecs run in memory for SQL; pfiles write a progress projection with cooldowns, feeding and daily tracking cleared. MySQL hex literals avoid SQL-mode quoting differences. Tables must use InnoDB; missing/unavailable/corrupt SQL fails closed. Existing selected pfile progress without its SQL history requires an explicit administrative import, never an automatic daily reset. Back up pfiles and these tables consistently. Do not delete SQL rows to reset a cap or repair a mismatch.

A completion is queued and checkpointed before credit. Award transactions lock the player's row, check the retained receipt and expected revision/state, update XP and daily usage, and insert the receipt together. Publish only after commit. If commit acknowledgement is uncertain, reload SQL before accepting more events. Removing the pending item and acknowledging the native claim happens afterward, so retries discover the receipt and do not pay twice. Login/copyover and periodic maintenance recover pending state; native SQL claim history provides recovery for retained receipts.

Work tokens are generated server-side at eligible acceptance/start, persist their baseline and original timestamps, and clear on successful consumption. Completed work waiting behind the bounded queue retains its completion stamp. SQL availability is required for durable earning; there is no file-based timer fallback. This transaction protects destiny rewards, not every native inventory/world save: those systems retain their existing persistence and recovery contracts.

## Bonus epic feats

All ten destinies earn one general epic feat point at destiny levels 2, 4, 6, 8 and 10, in addition to that level's ability. Entitlement is derived as `floor(D / 2)`. Study includes unspent entitlement in its normal epic feat pool and retains all existing prerequisites and point-spending rules. Bonus points are consumed before ordinary epic points. Cancelling spends nothing; saved spending and learned feats share the same pfile checkpoint. Reopening study, reconnecting and repeated XP recovery cannot grant the same point again. Native respec clears learned feats and the spent entitlement counter, refunding the earned points. It preserves destiny XP, choice and SQL timers.

## Verification

Run:

```sh
python3 tests/run_epic_destiny.py
python3 tests/run_epic_destiny_mysql.py
python3 tests/run_epic_destiny_runtime.py
```

The first suite checks production rules, strict state codecs, the complete 385-day simulation and exhaustive mixed native/bonus study accounting. The other suites launch disposable socket-only MariaDB instances; they do not read game database configuration. They check SQL rollback, lost-acknowledgement replay, identity isolation, stale writers, temporal-state restoration, pfile projection, strict/no-backslash SQL mode, corruption/schema failures, job save retry, quest/template deduplication, expired events, below-30 contract acceptance, actual participation/support, hunt precedence, all native SQL claim bridges, daily caps, resource preservation and progress output. Runtime fixtures exercise even-level feat availability, cancellation, spending once and respec refunds.

Relevant existing crafting/harvesting, supply order, study/spellcaster, bounty, delivery and expedition recovery fixtures were also run. Their outer destiny service is explicitly disabled for unenrolled characters; earning itself is covered by the destiny runtime suite. Both CMake and Autotools native builds are required. Production balance and live migration/release validation remain phase 8 work.

## Independent destiny respec

`destiny respec list` lists paths; `destiny respec <number|alias>` previews the switch and feat removals. Repeat with `confirm` to apply. Divine Exemplar also accepts `positive` or `negative`. Enrollment, level 30, a playing character outside combat/crafting/study, and valid alignment/patron are required.

Switching removes half of destiny XP and recalculates destiny level. It preserves daily allowances, cooldowns, migration history, character classes and ordinary feat purchases. It clears destiny branches and companion identity. Vampire feeding state is cleared when leaving Vampire. Unspent entitlement remains available; spent destiny points are refunded by removing their exact purchases. Pfile records retain feat, original rank and relevant weapon/school/skill/class/power/spell subchoices. Native character respec clears this provenance alongside learned feats.

The switch and its feat-removal intent commit together in MySQL (`epic_destiny_respecs`). The pfile stores the applied sequence acknowledgement. A failed pfile save or restart replays the committed intent once; ambiguous history fails closed. Recovery adjusts native stat/resource/feat side effects without healing or resetting timers. Apply the updated SQL migration before running this version; it contains five destiny tables. Older experimental pfiles with spent destiny points but no purchase provenance require repair before use; ranks are never guessed.
