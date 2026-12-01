-- Separate entry so repeating this migration preserves all other help text.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES ('DESTINY_DEATH_KNIGHT','character',REPLACE('DEATH KNIGHT DESTINY

Death Knight is an evil undead martial destiny. Use destiny list for current
availability and destiny inspect deathknight to review its ten milestones.
While staged, selection and respec into this path are unavailable.

The path preserves your base race and class levels. At destiny level 1 it
grants undead identity and weapon and unarmed combat benefits while you
remain evil. Losing evil alignment suspends its identity and powers;
restoring evil alignment restores eligibility.

Its milestones include Death Strike, Aura of Dread, Dread Command, Grave Ward,
and Deathless Champion. Hostile effects follow normal target protection,
saving throws and immunities. Inspect the path for values and cooldowns.

See also: DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),
  min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;
INSERT IGNORE INTO help_keywords(help_tag,keyword)
VALUES ('DESTINY_DEATH_KNIGHT','destinydeathknight');
