-- Consolidate the PETS and PETPROGRESSION entries into one reusable help topic.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES ('pets','general',REPLACE('PETS AND COMPANIONS

Pet shops sell pets, mounts and mercenaries. These are separate from class
companions and summoned followers; follower limits depend on the category.
Use PETS to see your followers and their limits.

COMMANDS
  pets                         List followers and advancement progress
  pets fallen                  List stored fallen companions
  pets revive <ID>             Revive a fallen companion for gold
  pets discard <ID> CONFIRM    Recover gear and permanently discard it
  pets train <pet> <skill>     Spend a companion training point

PURCHASED PET ADVANCEMENT
Newly purchased pets, mounts and mercenaries start at the level shown by
their shop or creature, not necessarily level 1. When a pet is alive,
with you and fighting an enemy that awards you experience, it earns its
own pet XP. Your own XP is not reduced. It levels automatically; each
level costs 100,000 pet XP times the level it is reaching.

A purchased pet cannot earn advancement XP while its level is at or above
your level. Its maximum level is 30. PETS and GROUP show "Level cap" at
either limit; this does not necessarily mean the pet has reached level 30.
For example, a level 15 mercenary with a level 14 or 15 owner cannot earn
pet XP. Once the owner reaches level 16, it can earn XP toward level 16,
which costs 1,600,000 pet XP. XP cannot be banked past the current cap.

Each level adds 10 maximum HP and 1 AC. Even levels add 1 attack and damage;
every fourth level improves saves. Gaining maximum HP does not heal wounds.
Older saved followers cannot always be identified as purchased pets.

COMPANION TRAINING
Permanent class companions earn training XP instead of levels through this
system. Their ordinary class-based level rules still apply. The companion
must be alive and with you, normally fighting the enemy. A ridden mount or
present familiar can earn XP while supporting you. Temporary summons,
short-lived reflections, player kills, charmed enemies, purchased pets as
targets and trivial one-XP rewards do not provide training XP.

There are ten training ranks, each granting one skill point. Rank 1 costs
100,000 XP, rank 2 costs another 200,000, and each later rank costs 100,000
times its rank. Spend points with PETS TRAIN <pet> <skill>:

  health   +20 maximum HP           attack   +1 attack
  damage   +1 damage                armor    +1 AC
  saves    +1 to all saving throws

Each skill costs one point and can be chosen up to five times. You and the
companion must be together and out of combat. Use 2.name to select a second
matching companion. Health training does not heal existing wounds.

FALLEN COMPANIONS
Permanent companions are stored on death with their progress, equipment,
carried items and gold. PETS FALLEN lists them. PETS REVIVE <ID> costs
500 carried gold per companion level; you must be out of combat and have a
free follower slot. PETS DISCARD <ID> CONFIRM returns its gear and gold and
permanently deletes that companion and its progress. Make inventory space
first. Temporary summons follow their normal rules.

Training for class companions acquired through CALL persists through
dismissal and re-summoning. Each kind of called companion has its own
training record. Purchased pets retain their own separate progression.
Dismissing or logging out with a living main eidolon returns its equipment
and gold to you; fallen eidolon gear remains stored until revival or discard.
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),
 min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;

-- Keep historical lookups and add the hyphenated forms used by HELP.
INSERT IGNORE INTO help_keywords(help_tag,keyword)
SELECT 'pets',keyword FROM help_keywords WHERE help_tag='PETPROGRESSION';
INSERT IGNORE INTO help_keywords(help_tag,keyword)
SELECT 'pets',REPLACE(keyword,' ','-') FROM help_keywords
WHERE help_tag IN ('pets','PETPROGRESSION') AND keyword LIKE '% %';
INSERT IGNORE INTO help_keywords(help_tag,keyword) VALUES
 ('pets','pets'),('pets','petprogression'),('pets','pet-progression'),
 ('pets','pet-training'),('pets','companion-training');
DELETE FROM help_entries WHERE tag='PETPROGRESSION';
