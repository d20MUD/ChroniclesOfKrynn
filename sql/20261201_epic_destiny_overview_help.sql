-- Concise, player-facing overviews. Safe to rerun on each game database.
INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES
('DESTINY_LICH','character',REPLACE('LICH DESTINY

A master of death and forbidden magic, the Lich trades mortality for
undead power. This evil path gains a paralyzing touch, an aura of dread,
resistance and immunities, and a rejuvenation that can avert death.
Its later choices strengthen necromancy or its deadly touch.

For every milestone, choice and cooldown: destiny inspect lich
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_VAMPIRE','character',REPLACE('VAMPIRE DESTINY

The Vampire is an undead predator with formidable defenses and a thirst
for blood. Its powers include blood drain, animal forms, domination,
children of the night, gaseous form and a vampire spawn. Sunlight and
running water remain dangerous, and feeding rules still apply.

For every milestone, choice and cooldown: destiny inspect vampire
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_CHAMPION','character',REPLACE('ETERNAL CHAMPION DESTINY

The Eternal Champion is a warrior whose legend is forged in battle.
Choose an assault, bastion or pursuit discipline, then gain a powerful
signature strike, greater toughness, a defensive Last Stand and the
ability to survive a potentially lethal blow.

For every milestone, choice and cooldown: destiny inspect champion
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_DIVINE','character',REPLACE('DIVINE EXEMPLAR DESTINY

A Divine Exemplar channels a patron''s power to protect, heal or judge.
Choose a calling and develop an invocation, an aura that aids your group,
healing intervention and an Avatar of Faith. Later choices support martial
combat or eligible spellcasting.

For every milestone, choice and cooldown: destiny inspect divine
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_ARCHMAGE','character',REPLACE('ARCHMAGE DESTINY

The Archmage masters the flow of magical power. Specialize in a school or
choose a universal approach, then gain arcane surge, deeper reserves,
spell penetration, a protective refuge and arcane apotheosis. Reserve
choices include eligible spell slots, PSP capacity or self-healing.

For every milestone, choice and cooldown: destiny inspect archmage
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_PRIMAL','character',REPLACE('PRIMAL SOVEREIGN DESTINY

The Primal Sovereign draws strength from beast, storm or earth. Strike
with primal force, recover health, form a companion or solitary bond, and
call upon guardian defenses and an Avatar of the Wild. Later strikes can
challenge multiple foes for some aspects.

For every milestone, choice and cooldown: destiny inspect primal
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_TRICKSTER','character',REPLACE('LEGENDARY TRICKSTER DESTINY

The Legendary Trickster survives through precision, deception or mobility.
Use a dirty trick to hinder an enemy, improve your defenses against
maneuvers, vanish from sight and attempt an impossible escape. Choose
between precision mastery and a reliable opportunist''s attack.

For every milestone, choice and cooldown: destiny inspect trickster
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_MIND','character',REPLACE('ASCENDANT MIND DESTINY

The Ascendant Mind sharpens thought into a weapon and a shield. Choose a
mental discipline, strike with Mind Lance, recover PSP or health, and
raise a psychic barrier. Transcendent Mind strengthens your mental focus
and eligible magic. Mind-affecting immunity can defeat Mind Lance.

For every milestone, choice and cooldown: destiny inspect mind
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_CREATION','character',REPLACE('MASTER OF CREATION DESTINY

The Master of Creation combines ingenuity with combat and craft. Focus on
weapons, armor or devices; choose a bomb, salve or ward; repair yourself;
and share defensive ingenuity with your group. Magnum Opus overcharges
your chosen focus while its equipment requirements remain satisfied.

For every milestone, choice and cooldown: destiny inspect creation
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_SEEKER','character',REPLACE('ETERNAL SEEKER DESTINY

The Eternal Seeker collects discoveries and techniques from many paths.
Choose distinct passive discoveries, an offensive or supportive technique,
a way to recover resources and a defensive response. At the pinnacle,
perfect your first technique or learn a second with a shared cooldown.

For every milestone, choice and cooldown: destiny inspect seeker
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE),
('DESTINY_DEATH_KNIGHT','character',REPLACE('DEATH KNIGHT DESTINY

The Death Knight is an evil undead warrior bound by a dark oath. Its
powers include Death Strike, an aura of dread, Dread Command, Grave Ward
and a last defense against an eligible lethal hit. Losing evil alignment
suspends its oath and powers until evil alignment is restored.

For every milestone, choice and cooldown: destiny inspect deathknight
See also: HELP DESTINY
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),
 min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;

INSERT IGNORE INTO help_keywords(help_tag,keyword) VALUES
('DESTINY_LICH','destinylich'),('DESTINY_LICH','destiny lich'),('DESTINY_LICH','lich destiny'),
('DESTINY_VAMPIRE','destinyvampire'),('DESTINY_VAMPIRE','destiny vampire'),('DESTINY_VAMPIRE','vampire destiny'),
('DESTINY_CHAMPION','destinychampion'),('DESTINY_CHAMPION','destiny champion'),('DESTINY_CHAMPION','eternal champion'),
('DESTINY_DIVINE','destinydivine'),('DESTINY_DIVINE','destiny divine'),('DESTINY_DIVINE','divine exemplar'),
('DESTINY_ARCHMAGE','destinyarchmage'),('DESTINY_ARCHMAGE','destiny archmage'),('DESTINY_ARCHMAGE','archmage destiny'),
('DESTINY_PRIMAL','destinyprimal'),('DESTINY_PRIMAL','destiny primal'),('DESTINY_PRIMAL','primal sovereign'),
('DESTINY_TRICKSTER','destinytrickster'),('DESTINY_TRICKSTER','destiny trickster'),('DESTINY_TRICKSTER','legendary trickster'),
('DESTINY_MIND','destinymind'),('DESTINY_MIND','destiny mind'),('DESTINY_MIND','ascendant mind'),
('DESTINY_CREATION','destinycreation'),('DESTINY_CREATION','destiny creation'),('DESTINY_CREATION','master of creation'),
('DESTINY_SEEKER','destinyseeker'),('DESTINY_SEEKER','destiny seeker'),('DESTINY_SEEKER','eternal seeker'),
('DESTINY_DEATH_KNIGHT','destinydeathknight'),('DESTINY_DEATH_KNIGHT','destiny deathknight'),('DESTINY_DEATH_KNIGHT','death knight destiny');

-- The help command normalizes spaces to hyphens before database lookup.
INSERT IGNORE INTO help_keywords(help_tag,keyword)
SELECT help_tag,REPLACE(keyword,' ','-') FROM help_keywords
WHERE help_tag IN ('DESTINY_LICH','DESTINY_VAMPIRE','DESTINY_CHAMPION',
 'DESTINY_DIVINE','DESTINY_ARCHMAGE','DESTINY_PRIMAL','DESTINY_TRICKSTER',
 'DESTINY_MIND','DESTINY_CREATION','DESTINY_SEEKER','DESTINY_DEATH_KNIGHT')
 AND keyword LIKE '% %';
