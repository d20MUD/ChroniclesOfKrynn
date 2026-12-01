# Ascendant Mind

Ascendant Mind is available independently of the other staged phase 7 paths.
It has no class requirement. At character level 30, use `destiny inspect mind`
to review its milestones and `destiny select mind confirm` to enroll.

At destiny level 1, `destiny choice 1` selects Focus, Insight, or Will.
Focus improves penetration for ordinary spells, powers and Eldritch Blast;
Insight improves AC; Will improves Will saves. At level 5, choose PSP recovery
if the character has native PSP, or Inner Renewal for self-healing. Choices
are permanent until destiny respec.

Use `destiny use 3 <enemy>` for Mind Lance, `destiny use 5` for the selected
recovery, `destiny use 8` for Psychic Barrier, and `destiny use 10` for
Transcendent Mind. Mind-affecting immunity negates Mind Lance. Saves, normal
target restrictions and damage defenses apply; a legal attempt consumes its
cooldown even when resisted. Recovery refuses a fully wasted use.

Destiny cooldowns are committed before the effect, survive logout and respec,
and continue offline. Temporary effects end on logout, death or respec. The
`EPIC_DESTINY_MIND_ENABLED` build switch controls new selections and respecs
into this path without deleting saved progress.

The repeatable `sql/20261130_epic_destiny_paths_help.sql` migration adds
`help destinymind`; deployment remains separate from this workspace change.

Verification: `tests/run_epic_destiny_effects.py` covers each discipline and
milestone, contextual saves, choice prerequisites, cooldowns and windows;
`tests/run_epic_destiny_phase7a_native.py` exercises native Mind Lance damage,
save outcomes, immunity, capstone interaction and bounded PSP recovery.
