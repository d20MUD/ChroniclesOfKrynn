# Monster ability damage and drain

In `medit`, select **T) Monster Abilities**, **1) Offense and Combat Attacks**,
then **1) Ability Damage and Drain**. Configure the fields with commands such as:

```
ability 3
chance 25
die 6
save 0
dc 18
type drain
```

This gives the mob a 25% chance on a successful attack to inflict 1d6
Constitution drain unless the target succeeds at a DC 18 Fortitude save.
The menu lists the numbers for the six abilities and five saving throw types.
A configured ability appears in color with a `(set)` indicator. In the Offense
list, use `delete 1` to clear its settings, or set `ability 0` to disable it.
The die size and DC range from 1 to
100, and the chance ranges from 0 to 100. Save the mob normally on exiting
medit; its configuration is stored with its prototype.

A failed save applies the rolled damage or drain, stacking with previous hits.
The affected score is floored at 1. Damage heals one point per affected score
per in-game day (30 real minutes) while the character is active. Drain does not
heal naturally. Lesser restoration removes one affected score and type;
restoration removes all monster ability damage and drain. Effects use the
normal character affect persistence system, so logging out does not clear
them; natural healing pauses while logged out. The existing game calls its
stronger spell `restoration` rather than `greater restoration`.
