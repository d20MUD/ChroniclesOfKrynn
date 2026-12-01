-- Separate path entries preserve the main DESTINY help and are safe to rerun.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES
('DESTINY_MIND','character',REPLACE('ASCENDANT MIND

At character level 30, use destiny inspect mind to review the path and
its current availability. Select it with destiny select mind confirm.

At level 1 choose Focus, Insight or Will with destiny choice 1. At level 5
choose PSP recovery when eligible, or Inner Renewal to heal yourself.
Use destiny use 3 <enemy> for Mind Lance, destiny use 5 for recovery,
destiny use 8 for Psychic Barrier and destiny use 10 for Transcendent Mind.
Mind-affecting immunity negates Mind Lance. A valid resisted attempt still
uses its cooldown; a completely wasted recovery is rejected.

See also: DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_PRIMAL','character',REPLACE('PRIMAL SOVEREIGN

Use destiny inspect primal to review the path and its availability. Choose
Beast, Storm or Earth at level 1. Storm also requires a fire, cold or
electricity detail. At level 5 choose Solitary or bind one eligible owned
animal companion, eidolon or dragon mount by name. Purchased pets do not
qualify. The companion bonus suspends if ownership or eligibility is lost.

Use destiny use 3 [enemy] for Primal Strike, destiny use 4 for Nature''s
Recovery, destiny use 8 for Guardian and destiny use 10 for Avatar. Storm
and Earth strikes become area powers at level 9. Normal target restrictions,
saves and immunities apply. Storm Avatar enhances its selected element.

See also: DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_TRICKSTER','character',REPLACE('LEGENDARY TRICKSTER

Use destiny inspect trickster to review the path and its availability.
Choose Precision, Deception or Mobility at level 1. At level 5 choose
Precision Mastery, which requires sneak attack, or Opportunist.

Use destiny use 3 [enemy] for Dirty Trick, 4 for Escape Artist, 7 for
Vanish, 8 for Uncanny Survival and 10 for Impossible Escape. Dirty Trick
uses a weapon or unarmed strike and still deals damage against targets
immune to blindness. Vanish ends on hostile actions. Impossible Escape
attempts a normal flee, which can fail if no legal exit is available.

See also: DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_CREATION','character',REPLACE('MASTER OF CREATION

Use destiny inspect creation to review the path and its availability.
Choose a Weapon, Armor or Device focus at level 1, then Bomb, Salve or
Ward at level 3. The chosen device does not consume or create an item.
Weapon focus permits unarmed combat. Armor requires worn body armor;
Device requires a held or wielded wand, staff, quarterstaff, spellbook or
instrument. Equipment-dependent benefits suspend if the focus is lost.

Use destiny use 3 [target] for the device, 6 for Emergency Repairs,
7 for Shared Ingenuity and 10 for Magnum Opus. Removing your focus ends
its overcharge; re-equipping it does not restart the effect or cooldown.

See also: DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_SEEKER','character',REPLACE('ETERNAL SEEKER

Use destiny inspect seeker to review the path and its availability.
Choose three distinct discoveries at levels 1, 4 and 7. Arcana requires
eligible casting. At level 9 choose which discovery to double.

At level 3 choose Strike, Mend, Shelter or Spark and activate it with
destiny use 3 [target]. At level 5 choose PSP, movement or healing
recovery; level 8 offers Evasive, Resolute or Mobile. At level 10 choose
another technique or Perfect Technique. Both techniques share one cooldown;
Perfect Technique improves the first and reduces its cooldown.

See also: DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),
  min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;
INSERT IGNORE INTO help_keywords(help_tag,keyword) VALUES
('DESTINY_MIND','destinymind'),('DESTINY_PRIMAL','destinyprimal'),
('DESTINY_TRICKSTER','destinytrickster'),('DESTINY_CREATION','destinycreation'),
('DESTINY_SEEKER','destinyseeker');
