INSERT INTO help_entries(tag,category,entry,min_level,max_level,auto_generated)
VALUES ('ACCOUNT_ALIGNMENT','character',REPLACE('ALIGNMENT AND ETHOS

Your alignment and ethos are chosen at creation and do not change through
ordinary play. You can change either one using account experience:

  accexp align good|neutral|evil
  accexp ethos lawful|neutral|chaotic

Each change costs 2000 account XP. Changing one keeps the other as it is;
choosing your current value costs nothing. Alignment-based abilities and
equipment may change when your alignment or ethos changes.
',CHAR(10),CONCAT(CHAR(13),CHAR(10))),0,1000,FALSE)
ON DUPLICATE KEY UPDATE category=VALUES(category),entry=VALUES(entry),min_level=VALUES(min_level),max_level=VALUES(max_level),auto_generated=FALSE;
INSERT IGNORE INTO help_keywords(help_tag,keyword) VALUES
('ACCOUNT_ALIGNMENT','account-alignment'),('ACCOUNT_ALIGNMENT','alignment-change'),
('ACCOUNT_ALIGNMENT','ethos-change'),('ACCOUNT_ALIGNMENT','accexp-align'),
('ACCOUNT_ALIGNMENT','accexp-ethos');
