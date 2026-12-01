-- Refresh the Archmage entry on installations which already ran its original help migration.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES ('DESTINY_ARCHMAGE','character',REPLACE('ARCHMAGE DESTINY

Use destiny inspect archmage to review its ten milestones and destiny choice
to select available milestone options.

School specialty improves eligible spells of one known or prepared school;
Universalist improves penetration for ordinary spells, powers and blasts.
Surge and Apotheosis enhance ordinary casting, while Refuge provides temporary
hit points. Powers use their listed actions and durable cooldowns.

Deep Reserves offers PSP capacity, Wellspring self-healing, or additional
spell slots for an eligible existing casting class. Choose a class when
selecting the spell-slot option. One slot is added to each available spell
circle from first through third. New slots start spent and recover normally;
prepared casters must prepare a spell in the new slot. This does not grant a
new spell list or casting class.

Respec removes half your destiny XP and requires a confirmation code.

See also: DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),
  min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;
INSERT IGNORE INTO help_keywords(help_tag,keyword)
VALUES ('DESTINY_ARCHMAGE','destinyarchmage');
