# Archmage

Archmage is enabled. `destiny inspect archmage` describes its milestones and
`help destinyarchmage` describes its choices. School specialty checks known and
prepared spells, including the preparation queue. Universalist supports ordinary
spells, powers and Eldritch Blast without granting casting abilities. Surge and
Apotheosis use the highest applicable percentage. Deep Reserves offers PSP
capacity, Wellspring healing, or spell slots for an existing eligible class.

The slot choice grants one slot in each available spell circle from first
through third for the selected class. Slots begin spent: spontaneous classes
recover them through their normal recovery queue, and prepared classes must
prepare spells to use them. Circles unlocked later also begin spent. No new
casting class or spell list is granted.

The choice and its slot-grant intent commit together in SQL. A character-file
checkpoint records the grant acknowledgement, selected class, affected circles,
and native recovery queue together. Recovery replays an unacknowledged intent
and suppresses benefits until the checkpoint succeeds. Respec removes bonus
capacity and excess prepared spells while preserving spontaneous recovery
entries. Respec costs half the character's destiny XP and requires the displayed
confirmation code.

Before deploying the executable, apply
`sql/20261201_epic_destiny_archmage_slots.sql`. Apply
`sql/20261201_epic_destiny_archmage_release_help.sql` to refresh in-game help;
the latter is repeatable and updates installations that ran the earlier help
migration. The journal must be available for a spell-slot choice to commit.

The native integration suite covers milestone boundaries and casting-class
eligibility, spontaneous and prepared slots, interrupted checkpoints, stale
character-file state, replay, serialization, later-unlocked circles and respec.
The MySQL suite checks transaction rollback and grant intent replay. The native
fixture injects checkpoint failures and reconstructs restart state; it does not
launch a separate production server process.
