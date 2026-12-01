-- Update the DB mirror used by web feat information; the game rebuilds this from feats.c on boot.
CREATE TABLE IF NOT EXISTS feat_info (
  feat_id INT NOT NULL PRIMARY KEY,
  name TEXT NULL,
  in_game TINYINT NOT NULL,
  can_learn TINYINT NOT NULL,
  can_stack TINYINT NOT NULL,
  feat_type INT NOT NULL,
  short_description LONGTEXT NULL,
  description LONGTEXT NULL,
  epic TINYINT NOT NULL,
  combat_feat TINYINT NOT NULL,
  event INT NOT NULL,
  teamwork_feat TINYINT NOT NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

UPDATE feat_info SET
  short_description='+2 spell DC, +5% potency and +10% duration in the chosen school',
  description='+2 to all spell dcs for all spells in school/domain. Transmutation improves polymorph stats. Conjuration increases summon creature spell stats. Necromancy increases undead follower stats. Each focus tier also grants +5% spell potency and +10% spell duration in the chosen school. This will not work on psionic powers or warlock abilities/spells.'
WHERE feat_id=88;
UPDATE feat_info SET
  short_description='+2 spell DC, +5% potency and +10% duration in the chosen school',
  description='+2 to all spell dcs for all spells in school/domain. Transmutation improves polymorph stats. Conjuration increases summon creature spell stats. Necromancy increases undead follower stats. Each focus tier also grants +5% spell potency and +10% spell duration in the chosen school. This will not work on psionic powers or warlock abilities/spells.'
WHERE feat_id=219;
UPDATE feat_info SET
  short_description='+3 spell DC, +5% potency and +10% duration in the chosen school',
  description='+3 to all spell dcs for all spells in school/domain. Transmutation improves polymorph stats. Conjuration increases summon creature spell stats. Necromancy increases undead follower stats. Each focus tier also grants +5% spell potency and +10% spell duration in the chosen school. This will not work on psionic powers or warlock abilities/spells.'
WHERE feat_id=642;
