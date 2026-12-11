-- Player help for the lycanthrope epic destiny.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES ('DESTINY_LYCANTHROPE','character',REPLACE('LYCANTHROPE DESTINY

The Lycanthrope preserves your original race and class. At destiny rank 1,
choose werebear, wererat, weretiger, or werewolf with destiny choice 1.
Your choice determines your animal and hybrid appearance.

Use destiny use 1 animal, destiny use 1 hybrid, or destiny use 1 humanoid
to change shape. Each change takes a standard action. Animal form uses
native wild shape restrictions; hybrid form retains humanoid equipment and
casting. You cannot combine these forms with another shape or disguise.

Destiny benefits and combat abilities require animal or hybrid form.
Beast''s Vitality raises current and maximum HP for two minutes, with a
five-minute cooldown. Savage Strike strengthens weapon and unarmed hits
for two combat rounds. Later milestones grant recovery and Apex Predator.
For the full progression and cooldowns, use destiny inspect lycanthrope.

See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),
  min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;
INSERT IGNORE INTO help_keywords(help_tag,keyword)
VALUES ('DESTINY_LYCANTHROPE','destinylycanthrope'),
       ('DESTINY_LYCANTHROPE','lycanthrope'),
       ('DESTINY_LYCANTHROPE','werebear'),
       ('DESTINY_LYCANTHROPE','wererat'),
       ('DESTINY_LYCANTHROPE','weretiger'),
       ('DESTINY_LYCANTHROPE','werewolf');
