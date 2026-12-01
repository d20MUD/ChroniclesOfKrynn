-- Staff help for reviewing available vnums in the current zone.
INSERT IGNORE INTO help_entries(tag,entry,min_level,max_level,auto_generated) VALUES
('VNUMREVIEW',
'Usage: vnumreview\r\n\r\nLists unused vnums for rooms, mobs, objects, shops, triggers and quests\r\nin your current zone. Available consecutive vnums appear as ranges.\r\nYou must have builder access to the zone; locked zones cannot be edited.\r\nThe command reviews loaded indexes and does not reserve vnums.\r\n',31,1000,FALSE);
INSERT IGNORE INTO help_keywords(help_tag,keyword) VALUES ('VNUMREVIEW','vnumreview');
