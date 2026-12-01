# Primal Sovereign

Primal Sovereign is selectable through `EPIC_DESTINY_PRIMAL_ENABLED`, enabled by default. Its ten milestones are defined in [section 3.6 of the version 1 specification](EPIC_DESTINY_PHASE_0_SPECIFICATION.md).

Choose Beast, Storm, or Earth at level 1. Storm also requires a permanent fire, cold, or electricity choice. At level 5, Solitary benefits the character; Companion binds one named, living, owned animal companion, eidolon, or dragon mount with the required native class feature. The companion is identified by its saved UUID. Purchased pets and other summons do not qualify, and the bonus suspends if eligibility is lost.

Primal Strike uses a native weapon or unarmed attack for Beast. Storm and Earth use saved damage, becoming room-area powers at level 9; Earth knockdown respects native protections. Nature's Recovery uses normal healing rules. Guardian and Avatar are temporary effects with durable cooldowns. Storm Avatar enhances the chosen energy on ordinary casts and audited direct player abilities, not automatic procs, retaliation, item casts, scripts, or summoned creatures.

Tests cover all aspect and solitary milestones, the companion's ownership and stat rebuilds, recovery, Guardian and Avatar, and native Beast, Storm and Earth combat. A companion's cached HP is refreshed immediately when SQL recovery restores the bond or a respec removes it, without refilling HP. Native tests also exercise Storm Avatar on casts, elemental monk and domain powers, bloodline attacks, dragonborn breath, and alchemist bombs. Respec removes half of destiny XP and retains daily accounting and cooldowns.

The repeatable `sql/20261130_epic_destiny_paths_help.sql` migration adds `help destinyprimal` when deployed.
