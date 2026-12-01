# Epic Destiny Phase 1 — Core model and persistence

Complete. Phase 2 updates the original storage implementation to the requested split: ordinary destiny progress in the pfile, timers/activity tracking and durable award recovery in MySQL. There are no filesystem sidecar journals.

The core (`src/epic_destiny.h` / `.c`) defines stable destiny/category/branch IDs, ten cumulative thresholds, 64-bit XP, eligibility, immutable selection/choice/award preparations, milestone queries and validation. Levels are derived from XP. Stat rebuilding does not grant benefits or refill resources.

`src/epic_destiny_persistence.h` / `.c` provides bounded, checked codecs. A canonical `Dest: 1` pfile block retains destiny, XP, enrollment/award sequence, permanent choices and migration metadata. Its temporal fields are empty placeholders: cooldowns, feeding history and daily usage come from SQL. Unknown, malformed, duplicated, truncated or overflowing records refuse loading and preserve the original pfile.

`src/epic_destiny_player.h` / `.c` validates campaign deity IDs and binds the character's permanent player ID to SQL recovery. New characters initialize to no destiny. Existing selected progress with missing SQL history is refused, rather than given a fresh daily allowance. SQL's last committed snapshot recovers an award whose pfile acknowledgement was lost. A pfile ahead of SQL is refused. Player deletion retains SQL history under its permanent ID.

Selection and choice callers must commit prepared states with `epic_destiny_player_commit()`. Do not assign XP or mutate the core state directly. Ordinary character saves checkpoint temporal state using revision compare-and-swap. Ability code in later phases must use the same checkpoint/commit APIs to preserve cooldowns. See [Phase 2](EPIC_DESTINY_PHASE_2.md) for schema, transaction order, activity adapters and current tests.

Both build systems include the modules. Character migration, destiny enrollment commands and combat powers remain later work.
