# Death Knight implementation and acceptance

Death Knight is enabled by default through `EPIC_DESTINY_DEATH_KNIGHT_ENABLED`.
Apply `sql/20261201_epic_destiny_death_knight_release_help.sql` to refresh
`help destinydeathknight` on the game database. `destiny inspect deathknight`
shows the ten milestones and their values.

The native acceptance fixture covers milestone boundaries and class builds,
weapon and unarmed attack scope, resistances, wards, and hostile target checks.
Alignment changes suspend or restore the undead identity and powers, reconcile
maximum resources without healing, remove owned effects, and move newly
ineligible equipment to inventory. Tests cover negative-energy healing,
undead targeting, poison, critical and mind-affecting immunity, and restoration
of the ordinary behavior after oath loss.

Deathless Champion resolves after Defensive Roll, legacy lich rejuvenation and
Divine Sacrifice, and before Soulbound Infusion, Undying Vigor and the native
death-position survival feats. The native fixture checks those ordering cases,
durable cooldowns, storage failure, and same-hit rider suppression. It also
exercises Quivering Palm, True Judgment, Death Arrow, and turn-undead destruction
through their native attack or command handlers. The capstone excludes self,
environmental, scripted, administrative and nonlethal damage.

Audited direct hostile packets include native monster and equipment specials,
zone combat attacks, bardic and psionic attacks, magical weapon events,
dragon and domain attacks, and committed destiny powers. Legacy direct HP
mutations in special combat procedures invoke the execution survival checks
when they would be lethal; environmental and scripted damage remain excluded.
Arrow Storm, Inexorable Judgment, golem siege-frame slam and turn undead are
exercised through their command handlers, including PvP exclusions. Inexorable
Judgment, golem slam and turn undead reject protected player targets before
spending their cooldown; Arrow Storm skips them while resolving its area attack.

`tests/run_epic_destiny_phase7a_native.py` uses the real native handlers, a
fixture database and synthetic characters. It does not launch a separate
production game process. Phase 8 balance review and live deployment remain
separate from the automated acceptance tests.
