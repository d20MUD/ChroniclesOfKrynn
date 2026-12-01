-- Spell school focus now improves the strength and duration of associated spells.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES ('SPELLFOCUS','magic',REPLACE('SPELL FOCUS AND SCHOOL POTENCY

Spell Focus, Greater Spell Focus, Epic Spell Focus, and school-focused perks
improve spells from their associated school. Their existing spell DC bonuses
remain in place; potency and duration bonuses are added to those benefits.

FEATS
Each matching feat tier grants +5% spell potency and +10% spell duration:
Spell Focus, Greater Spell Focus, and Epic Spell Focus. The tier must be
selected for the spell''s school.

SCHOOL-FOCUSED PERKS
Each rank grants +2% spell potency and +5% spell duration. This applies to
Wizard and Sorcerer Enchantment focus, Inquisitor Divination focus, Ranger
and Summoner Conjuration focus, and Summoner Abjuration and Transmutation
focus. Existing DC and caster-level bonuses from those perks are unchanged.

WHAT IS IMPROVED
Potency increases spell damage, healing and restoration, and the strength of
positive or negative spell effects. Duration bonuses extend eligible timed
effects. Conjuration and Necromancy focus also increases summon duration;
matching conjured or undead followers gain additional health and damage.
These bonuses add to your other spell potency and duration bonuses.

See FEAT INFO <name> or PERK INFO <name> for a character''s exact feat and
perk descriptions. See SCHOOLS-OF-MAGIC for the school list.
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),
 min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;

INSERT IGNORE INTO help_keywords(help_tag,keyword) VALUES
 ('SPELLFOCUS','spell-focus'),('SPELLFOCUS','spellfocus'),
 ('SPELLFOCUS','spell focus'),('SPELLFOCUS','school-focus'),
 ('SPELLFOCUS','spell-potency'),('SPELLFOCUS','spell-duration');

-- Add a pointer to the detailed topic without duplicating the school reference.
UPDATE help_entries
SET entry=CONCAT(entry,CHAR(13),CHAR(10),CHAR(13),CHAR(10),
  'SCHOOL FOCUS EFFECTS',CHAR(13),CHAR(10),
  'School focus feats and perks add spell potency and duration to their existing',CHAR(13),CHAR(10),
  'benefits. Type HELP SPELLFOCUS for the bonuses and affected spell effects.')
WHERE tag='schools-of-magic' AND LOCATE('SCHOOL FOCUS EFFECTS',entry)=0;
