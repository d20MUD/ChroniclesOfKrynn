-- Player-facing destiny help; apply through the normal help migration process.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES ('DESTINY','character',REPLACE('EPIC DESTINIES

At character level 30 you can select a separate ten-level epic destiny.
Your character race, class levels, ordinary XP and alignment are preserved.
Lich requires evil alignment. Vampire permits every alignment, but good
vampires retain the normal restrictions on feeding on sentient creatures.
Lich and Vampire are destinies, rather than races for new characters.

Commands:
  destiny                          Status, XP, daily usage and pending choices
  destiny list                     Available and staged paths, with aliases
  destiny inspect <id|alias>        All ten milestones, costs and branches
  destiny select <id|alias>         Preview enrollment; repeat with confirm
  destiny choice <level>            Show numbered choices for that milestone
  destiny choice <level> <branch> [detail] [confirm]
  destiny use                      List unlocked activations and cooldowns
  destiny use <milestone> [target|wolf|bat|return]
  destiny respec                    Preview a separate destiny respec
  destiny recover                  Recover committed state and checkpoint it

At level 30 you can earn destiny XP before selecting a path; XP and levels
are banked until you select. Selection costs no gold,
ordinary XP or class levels. You must explicitly confirm selection. Branch
choices also require confirmation and cannot be replaced without a destiny
respec. Inspect your path for branch numbers and any required detail ID.
Choose while out of combat, crafting and study. Earned destiny benefits
remain after ordinary character-level loss; earning XP requires level 30.

Earn destiny XP through combat, harvesting, crafting, bounties, hunts,
quests/missions, expeditions/encounters, and logistics/service contracts.
Each category caps at 250 per day, with a combined cap of 1000. The daily
period resets at 00:00 UTC. Unused allowance does not carry over. Eligible
activity completions count once; native eligibility and anti-farming rules
still apply. Status shows your remaining allowance and XP to the next level.

The first destiny level takes 7000 XP, the second an additional 14000,
and so on. Level 10 requires 385000 cumulative XP: at least 385 days when
maxing the daily allowance. Levels 2, 4, 6, 8 and 10 each provide a free epic
feat point, spent through study with normal prerequisites.

Independent destiny respec can switch to another available, eligible path:
  destiny respec <id|alias> [positive|negative] [code]
It removes half your destiny XP (remaining XP is rounded down) and
recalculates your destiny level. It preserves daily usage and cooldowns,
clears choices and removes destiny-funded feat ranks. Available feat points
are recalculated from the new level. Review the loss and enter the generated
confirmation code within five minutes to proceed. Your ordinary character levels and feat purchases are preserved.
Temporary destiny effects and summons end. Daily limits never reset.

Eternal Champion and Divine Exemplar are available alongside Lich and Vampire.
Inspect a path for every milestone and its exact bonuses.

Eternal Champion:
  destiny select champion confirm
  destiny choice 1 <1|2|3> confirm   Assault, Bastion, or Pursuit
  destiny use 3 [enemy]             Signature Strike: one native attack
  destiny use 8                     Last Stand: 18-second defensive buff
Signature Strike adds 40 physical damage, upgraded to 80 at destiny level 9,
and uses normal hit, critical, armor and damage-reduction rules. At level 9
it also attempts a Fortitude-resisted attack penalty. Its cooldown is 30s.
Last Stand has a 180s cooldown. At level 10, a qualifying lethal blow instead
leaves you at 25% maximum HP, once per 900s; other resources are unchanged.

Divine Exemplar requires a current patron. Good patrons use positive energy,
evil patrons use negative energy. Choose positive or negative when selecting
a neutral patron, for example: destiny select divine negative confirm.
That patron''s energy choice is permanent, including after respecs away from
Divine Exemplar. Returning to the same patron remembers the choice.
  destiny choice 1 <1|2|3> confirm   Protection, Restoration, or Judgment
  destiny choice 4 <1|2> confirm     Arms or Mysteries
  destiny use 3 [target]            Invocation: ward, heal, or attack
  destiny use 5                     Aura of Conviction, 30s
  destiny use 8 [ally]              Intervention: heal and saving-throw buff
  destiny use 10                    Avatar of Faith, 24s
Arms supports weapon and unarmed builds. Mysteries requires an ordinary
known offensive spell, power or blast. Friendly targets must be yourself or
living grouped players in the room. Auras include you and up to five allies.
Judgment deals holy/unholy damage and permits a Will save for half damage.
Restoration Avatar echoes Invocation healing at 50% to up to five other
group players; it cannot echo Intervention or trigger further echoes.
Changing patron blocks new divine activations until the patron matches your
destiny again. Permanent defensive benefits remain. Cooldowns persist;
logout ends temporary buffs. Failed storage confirmation grants no effect.

Vampires can feed before unlocking Blood Drain:
  destiny use 1 <legal target>
Blood Drain at milestone 2 requires the current fighting target. Return
from wolf/bat form with destiny use 4 return. Dismiss gaseous form with
destiny use 8 return. Transformations cannot be stacked for free healing.
Cooldowns persist through logout; temporary effects, forms and minions do
not return after logout/restart. A failed storage confirmation grants no
repeat activation. Use destiny recover or contact staff if recovery fails.

Legacy transformation quest rewards now reveal the matching destiny and
explain selection. They never silently switch your path or reset your
character. Existing racial lich/vampire characters await the separate,
versioned migration; completing a quest does not migrate them.

All ten paths can be inspected. Staged paths open for selection and respec
when their complete abilities are enabled. Current availability is always
shown by destiny list.

Staff:
  destiny admin <online PC> inspect
  destiny admin <online PC> grant <1..70000> <reason-code> [confirm]
  destiny admin <online PC> clear-choices all <reason-code> [confirm]
Inspect requires immortal level. Changes require implementor level and an
idle lower-level target, with a reason code and explicit confirmation.
Grants cannot exceed the XP ceiling and do not reset daily allowances.
Choice repair retains XP, purchased feats, daily usage and cooldowns.
Changes create SQL receipts and staff audit logs. XP reductions and arbitrary
save-field edits are deliberately not provided.

See also: STUDY, SCORE, RELIGION
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;
INSERT IGNORE INTO help_keywords(help_tag,keyword) VALUES ('DESTINY','destiny'),('DESTINY','epicdestiny'),('DESTINY','epic-destiny'),('DESTINY','destinyxp');
-- Replace legacy race help as well, including installations with generated entries.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES ('RACE-LICH','character','Lich is an epic destiny for evil level 30 characters, not a selectable base race. Use destiny inspect lich for its ten milestones, costs, choices and cooldowns. New selection starts at zero destiny XP and requires confirmation. Quests no longer reset your classes, ordinary XP or alignment. Existing racial liches await the separate migration. See DESTINY.',0,1000,FALSE),
('RACE-VAMPIRE','character','Vampire is an epic destiny for level 30 characters of any alignment, not a selectable base race. Use destiny inspect vampire for its ten milestones, costs, choices and cooldowns. Feeding restrictions and sunlight/running-water weaknesses remain. New selection starts at zero destiny XP and requires confirmation. Existing racial vampires await the separate migration. See DESTINY.',0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;
INSERT IGNORE INTO help_keywords(help_tag,keyword) VALUES ('RACE-LICH','race-lich'),('RACE-LICH','lich'),('RACE-VAMPIRE','race-vampire'),('RACE-VAMPIRE','vampire');
UPDATE help_entries SET entry='Lich and Vampire are epic destinies rather than new character races. Use destiny inspect lich, destiny inspect vampire, and HELP DESTINY for milestone progression and confirmed selection. Existing racial characters await the separate migration.',auto_generated=FALSE WHERE UPPER(tag) IN ('LICH','VAMPIRE');
