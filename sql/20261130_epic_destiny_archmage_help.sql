-- Separate entry; safe to install again without changing other help topics.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES ('DESTINY_ARCHMAGE','character',REPLACE('ARCHMAGE DESTINY

Archmage is currently staged. Use destiny list for current availability and
destiny inspect archmage to review its ten milestones. Selection and respec
into the path are unavailable while it remains staged.

School specialty improves eligible spells of one known or prepared school;
Universalist improves penetration for ordinary spells, powers and blasts.
Surge and Apotheosis enhance ordinary casting, while Refuge provides temporary
hit points. Powers use their listed actions and durable cooldowns.

Deep Reserves offers PSP capacity for a character with PSP or Wellspring
self-healing. The class spell-slot option is still under development and
cannot be selected. No branch grants a new spell list or casting class.

See also: DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),
  min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;
INSERT IGNORE INTO help_keywords(help_tag,keyword)
VALUES ('DESTINY_ARCHMAGE','destinyarchmage');
