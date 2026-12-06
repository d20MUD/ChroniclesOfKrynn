-- Player-friendly overview of epic destiny progression. Safe to reapply.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES ('DESTINY','character',REPLACE('EPIC DESTINIES

An epic destiny is a path of legendary powers you can pursue alongside
your existing class. Choose from paths such as the Eternal Champion,
Archmage, Vampire or Death Knight, each with its own theme and abilities.

GETTING STARTED
At character level 30, use destiny list to see the available paths and
start earning destiny XP even before you choose a path. XP and levels earned
before selection are banked; they do not grant powers or feat points until
you choose a destiny.
Use destiny inspect <name> to read a path''s powers and requirements,
then destiny select <name> to preview your choice and confirm it.
You keep your race, classes, ordinary experience and alignment.
Some paths have additional requirements; inspect them before choosing.

GROWING IN POWER
Earn destiny experience by playing: fighting, completing quests and
missions, crafting, harvesting and other adventures can all contribute.
There are daily limits on each activity and on the total you can earn.
After choosing a path, your banked XP immediately unlocks its earned levels.
Your path has ten levels, each unlocking new powers or improvements.
Some milestones let you choose between abilities; other milestones grant
an epic feat point to spend through study.

USEFUL COMMANDS
  destiny                  View progress, daily limits and pending choices
  destiny list             See the paths and their availability
  destiny inspect <name>   Read a path''s powers and choices
  destiny select <name>    Preview a path before confirming it
  destiny choice <level>   Review an available milestone choice
  destiny use              See your available powers
  destiny use <level>      Use a power, adding a target if needed
  destiny respec           Review how to change paths

A destiny respec costs HALF of your destiny experience and requires a
confirmation code. Read the preview carefully before confirming.
For a short introduction to a particular path, try HELP DESTINY LICH,
HELP ETERNAL CHAMPION, or HELP followed by another destiny''s name.
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),
 min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;
INSERT IGNORE INTO help_keywords(help_tag,keyword) VALUES
 ('DESTINY','destiny'),('DESTINY','epicdestiny'),('DESTINY','epic-destiny'),
 ('DESTINY','epic-destinies'),('DESTINY','destinyxp');
