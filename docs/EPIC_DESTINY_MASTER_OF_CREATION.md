# Master of Creation

Master of Creation is selectable independently through `EPIC_DESTINY_CREATION_ENABLED` (enabled by default). Its ten milestones follow the version 1 specification in [section 3.9](EPIC_DESTINY_PHASE_0_SPECIFICATION.md). Select a Weapon, Armor or Device focus at level 1 and a Bomb, Salve or Ward at level 3 using the destiny choice interface. Devices are independent of focus and do not consume or create items.

Weapon focus works with weapons or unarmed; Armor requires worn body armor. Device focus requires a held or wielded wand, staff, quarterstaff, spellbook or instrument. The focus-dependent bonuses suspend while the equipment is ineligible. Removing relevant equipment cancels the level 10 overcharge; re-equipping does not restart it or reset its cooldown. Its device damage bonus replaces the ordinary focus percentage during the window.

The level 3 device improves at level 8; the level 6 self-heal and level 7 group buff use the normal restoration and group targeting rules. Activation cooldowns are committed durably before effects are applied, and respec removes half of destiny XP and retains cooldowns and daily accounting. Losing focus immediately clamps current HP to the reduced maximum without healing on restoration; unrelated equipment changes do not alter current HP.

Verification covers each focus and passive milestone, each device at levels 3 and 8, overcharge and equipment cancellation, recovery, group recipient limits, and player selection and respec. Native equipment tests cover all three focuses, losing and regaining HP capacity, unrelated equipment, and multiple implements. Native combat tests exercise Bomb's Reflex saves and fire immunity at both damage tiers.

The repeatable `sql/20261130_epic_destiny_paths_help.sql` migration adds `help destinycreation` when deployed.
