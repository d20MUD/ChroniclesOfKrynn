# Epic Destiny phase 7A

Phase 7A enables Eternal Champion and Divine Exemplar, including all ten
milestones and their choices. Lich and Vampire remain available. Ascendant
Mind, Primal Sovereign, Legendary Trickster, Master of Creation and Eternal
Seeker, Archmage and Death Knight have since been independently enabled.
Phase 6 migration has isolated native login and recovery coverage; a live
server and network smoke test remains a deployment step.

## Player commands

Players must be character level 30 to enroll. Selection begins at destiny
level 0; normal destiny XP unlocks the rewards below.

```text
destiny list
destiny inspect champion
destiny select champion confirm
destiny choice 1 1 confirm
destiny use
destiny use 3 <enemy>
destiny use 8

destiny inspect divine
destiny select divine positive confirm
destiny choice 1 2 confirm
destiny choice 4 1 confirm
destiny use 3 <ally>
destiny use 5
destiny use 8 <ally>
destiny use 10
```

Champion's level-1 choices are Assault (1), Bastion (2), and Pursuit (3).
Divine's level-1 choices are Protection (1), Restoration (2), and Judgment
(3). Divine's level-4 choices are Arms (1) and Mysteries (2). Arms supports
weapon and unarmed builds. Mysteries requires an ordinary offensive spell,
power, or blast. `destiny inspect` describes the exact values and costs.

Divine Exemplar requires a valid current patron. Good patrons use positive
energy and evil patrons use negative energy. Neutral patrons require an
explicit `positive` or `negative` choice on first enrollment or respec.
That choice is permanent per patron, including respecs away and back:

```text
destiny respec champion confirm
destiny respec divine confirm
```

Returning to a previously chosen patron remembers its energy. Respec keeps
XP, daily usage and cooldowns, clears branch choices, and applies the existing
destiny feat refund rules. A patron mismatch blocks new divine activations
but retains permanent defensive bonuses.

## Implemented milestones

| Level | Eternal Champion | Divine Exemplar |
|---|---|---|
| 1 | Assault attack/damage, Bastion AC/DR, or Pursuit AC/walking cost | Protection AC, Restoration healing, or Judgment attack/damage |
| 2 | +120 maximum HP, without refilling current HP | +2 resistance on all saves |
| 3 | Signature Strike: one native attack, +40 physical damage, standard action, 30s cooldown | Invocation: ward, heal, or holy/unholy attack with Will half, standard action, 60s cooldown |
| 4 | Acrobatics and trip/grapple defense | Arms attack/damage or Mysteries penetration/class spell damage |
| 5 | Contextual resistance against fear, paralysis and stun | Aura of Conviction: calling-dependent group buff, swift action, 120s cooldown |
| 6 | Upgraded Assault, Bastion or Pursuit | Upgraded Invocation pool/heal/damage |
| 7 | +8 ordinary weapon/unarmed damage per attack | Insight saves against fear and charm |
| 8 | Last Stand: DR 15 and +4 resistance saves for 18s, swift action, 180s cooldown | Intervention: heal plus +4 resistance saves for 18s, standard action, 180s cooldown |
| 9 | Signature Strike +80 and Fortitude-resisted -2 attack for 12s | Upgraded calling and aura |
| 10 | Negate a qualifying lethal hit and set HP to 25% maximum, 900s cooldown | Avatar of Faith: calling-dependent DR, Invocation healing echoes, or ordinary damage bonus for 24s, swift action, 300s cooldown |

Signature Strike uses the real hit path, including misses and normal damage
reduction. Its bonus applies once to the initiating attack and does not
multiply with critical damage. It cannot bypass queued attacks or formation
reach restrictions. The level-9 penalty permits a native Fortitude save.

Aura recipients are the caster plus up to five eligible living grouped
players in the room, chosen by stable player ID. Restoration Aura ticks at
6, 12, 18, 24 and 30 seconds. Restoration Avatar echoes Invocation healing
at 50% to up to five other players; it cannot echo Intervention or recurse.
Fixed destiny healing uses the existing fixed-heal route and applies the
calling's explicit modifier once.

Cooldowns commit to SQL before actions or effects are granted. Failed or
uncertain storage confirmation grants no effect. Cooldowns persist through
logout; temporary effects do not. Champion survival does not replenish move
or PSP and cannot repeatedly prevent lethal damage during its cooldown.

## Persistence and SQL

No new tables or columns are required for phase 7A. The existing Destiny
schema (`sql/20261127_epic_destiny_v001.sql`) remains required.

For an existing installation, import
`sql/20261128_epic_destiny_phase7a_help.sql` to refresh `help destiny`.
The bootstrap `sql/20261127_epic_destiny_help.sql` was also updated and
contains the same manual text. Both help scripts are idempotent. Reload help
using the normal operational procedure after importing it.

Per-patron energy choices use optional sorted `Dbnd` records in the existing
checksummed Destiny state stored in pfiles and SQL. Records without history
retain their previous bytes and checksum. Older active Divine records
capture their energy choice when respecing. No schema import is needed for
this extension. Older binaries cannot read records containing the extension;
retain consistent database/pfile backups for rollback.

`EPIC_DESTINY_PHASE_7A_ENABLED` defaults to 1 and controls new selection of
these paths. It is an availability gate, not a switch that removes benefits
from characters already enrolled.

## Verification

```text
cmake -S . -B build-agent-check
cmake --build build-agent-check -j4
python3 tests/run_epic_destiny.py
python3 tests/run_epic_destiny_mysql.py
python3 tests/run_epic_destiny_runtime.py
python3 tests/run_epic_destiny_effects.py
python3 tests/run_epic_destiny_login.py
python3 tests/run_epic_destiny_migration_scan.py
python3 tests/run_epic_destiny_acquisition.py
python3 tests/run_epic_destiny_phase7a_native.py --build build-agent-check
```

Focused fixtures exercise milestone boundaries across eleven class builds,
typed stacking, expiry, target legality, group limits, holy/unholy Invocation,
good/evil/neutral patron restrictions, recovery and permanent patron choices.
The native fixture links the actual server combat objects and checks armed
and unarmed Signature Strike at levels 3 and 9, SQL failure, peaceful-room
rejection, cooldowns and lethal-hit survival. It uses synthetic characters,
a private Unix-socket database and no game boot or player saves. Other
focused suites use address/undefined-behavior sanitizers where configured.

Native testing also found and fixed a missing effect-presence check in
elemental vulnerability: reserved damage must not gain vulnerability damage
when no vulnerability effect exists.

Implementation and disposable tests do not import the live database,
deploy a dev binary, restart a server, or complete phase 6's production
migration validation.
