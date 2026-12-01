-- Explain the current Solamnic calendar and lunar-phase reference.
INSERT INTO help_entries(tag, category, entry, min_level, max_level, auto_generated)
VALUES ('CALENDAR', 'general', REPLACE('CALENDAR OF KRYNN

The game calendar uses the Solamnic names for its seven-day week and
twelve-month year. Each month has 28 days, or four seven-day weeks; the
year has 336 days.

Weekdays:
  Linaras, Palast, Majetag, Kirinor, Misham, Bakukal, Bracha

Months:
  Newkolt, Deepkolt, Brookgreen, Yurthgreen, Fleurgreen, Holmswelt,
  Fierswelt, Paleswelt, Reapember, Gildember, Darkember, Frostkolt

The moons of Krynn follow their own cycles and influence eligible arcane
spellcasters. Their phases advance with the game calendar. For current
moon positions, conjunctions, and the effects of each phase, see MOONS
or use LOOK MOONS.

See also: MOONS, TIME, WEATHER
', CHAR(10), CONCAT(CHAR(13), CHAR(10))), 0, 1000, FALSE)
ON DUPLICATE KEY UPDATE
  category = VALUES(category), entry = VALUES(entry),
  min_level = VALUES(min_level), max_level = VALUES(max_level), auto_generated = FALSE;

INSERT IGNORE INTO help_keywords(help_tag, keyword) VALUES
('CALENDAR', 'calendar'),
('CALENDAR', 'date'),
('CALENDAR', 'months'),
('CALENDAR', 'weekdays'),
('CALENDAR', 'solamnic calendar');
