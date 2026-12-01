# Eternal Seeker

Eternal Seeker is available to any character at level 30. Review its
milestones with `destiny inspect seeker`, then enroll with
`destiny select seeker confirm`.

Choose distinct discoveries at destiny levels 1, 4 and 7. Blade, Ward,
Vitality, Resolve and Lore work without a casting class; Arcana requires
eligible spell, power or blast casting. At level 9, choose which of the three
discoveries to double. A discovery's benefits suspend if its prerequisite is
lost and return when it is restored.

At level 3 choose Strike, Mend, Shelter or Spark and use it with
`destiny use 3`, supplying an enemy for Strike or Spark if needed. At level 5
choose PSP, movement or healing recovery. At level 8 choose an evasive,
resolute or mobile window. At level 10 choose a different second technique or
Perfect Technique. The two-technique option uses one shared 60-second
cooldown; Perfect Technique instead improves the first technique and reduces
its cooldown to 30 seconds.

Cooldowns are committed before an effect and persist through logout and
destiny respec. Invalid targets and fully wasted healing or recovery uses do
not spend an action or cooldown. Temporary effects end on logout, death or
respec. The `EPIC_DESTINY_SEEKER_ENABLED` build switch controls new selections
and respecs into the path while preserving saved progress.

The repeatable `sql/20261130_epic_destiny_paths_help.sql` migration adds
`help destinyseeker` when deployed.

`tests/run_epic_destiny_effects.py` covers discovery values and doubling,
recovery and defensive choices, all technique upgrades, and every valid
second-technique pairing. `tests/run_epic_destiny_phase7a_native.py` covers
real weapon and unarmed strikes and native Spark damage and saves at each
upgrade tier.
