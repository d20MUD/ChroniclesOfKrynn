# Legendary Trickster

Legendary Trickster is selectable independently through `EPIC_DESTINY_TRICKSTER_ENABLED` (enabled by default). Its ten milestones are defined in [section 3.7 of the version 1 specification](EPIC_DESTINY_PHASE_0_SPECIFICATION.md).

Choose Precision, Deception or Mobility at level 1. At level 5, Precision Mastery requires native sneak attack and adds three dice only when native precision damage applies; Opportunist offers weapon damage without that prerequisite. If sneak attack is subsequently lost, the Precision Mastery dice suspend until it is restored.

Dirty Trick uses one native weapon or unarmed attack. The physical bonus still applies when the target cannot be blinded. Escape Artist improves defense against supported grapple and trip maneuvers; it does not automatically escape an existing grapple. Vanish follows native invisibility detection and ends on hostile actions. Impossible Escape grants its defenses and attempts a normal flee, which can fail if no legal exit is available.

Activations commit their cooldowns before applying effects. Respec removes half of destiny XP and preserves cooldowns and daily accounting. Coverage includes all three edge milestones, both level 5 choices, resistance and defenses, native weapon and unarmed Dirty Trick, blind immunity, native sneak damage, hostile spell invisibility removal and failed escape.

The repeatable `sql/20261130_epic_destiny_paths_help.sql` migration adds `help destinytrickster` when deployed.
