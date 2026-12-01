-- Apply before enabling destiny earning. All destiny persistence uses InnoDB.
-- Character IDs are permanent native player IDs, never names or account IDs.
CREATE TABLE IF NOT EXISTS epic_destiny_players (
 player_id BIGINT NOT NULL PRIMARY KEY,
 schema_version INT NOT NULL DEFAULT 1,
 revision BIGINT UNSIGNED NOT NULL,
 state MEDIUMTEXT CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 earnings MEDIUMTEXT CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 updated_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
 CONSTRAINT ed_player_positive CHECK (player_id > 0),
 CONSTRAINT ed_schema CHECK (schema_version = 1)
) ENGINE=InnoDB;
CREATE TABLE IF NOT EXISTS epic_destiny_receipts (
 player_id BIGINT NOT NULL,
 receipt VARCHAR(96) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 award_sequence BIGINT NOT NULL,
 category INT NOT NULL,
 requested INT NOT NULL,
 credited INT NOT NULL,
 occurred_at BIGINT NOT NULL,
 PRIMARY KEY(player_id,receipt),
 UNIQUE KEY ed_sequence(player_id,award_sequence),
 CONSTRAINT ed_receipt_owner FOREIGN KEY(player_id) REFERENCES epic_destiny_players(player_id),
 CONSTRAINT ed_credit CHECK (credited >= 0 AND credited <= requested)
) ENGINE=InnoDB;
-- Immutable death provenance survives callbacks, claim retries, and restart.
CREATE TABLE IF NOT EXISTS epic_destiny_deaths (
 player_id BIGINT NOT NULL,
 death_uid CHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 native_uid CHAR(32) CHARACTER SET ascii COLLATE ascii_bin DEFAULT NULL,
 receipt VARCHAR(96) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 category INT NOT NULL,
 amount INT NOT NULL,
 started_at BIGINT NOT NULL,
 occurred_at BIGINT NOT NULL,
 ready TINYINT NOT NULL DEFAULT 0,
 event_order BIGINT UNSIGNED NOT NULL AUTO_INCREMENT UNIQUE,
 PRIMARY KEY(player_id,death_uid),
 KEY ed_native(player_id,native_uid),
 KEY ed_death_recovery(player_id,ready,occurred_at),
 CONSTRAINT ed_death_category CHECK(category IN (1,4,5,7)),
 CONSTRAINT ed_death_ready CHECK(ready IN (0,1))
) ENGINE=InnoDB;
-- Freeze eligibility at native contract acceptance/outing start. An already
-- enrolled character cannot accept work below 30 and bank it for later.
CREATE TABLE IF NOT EXISTS epic_destiny_starts (
 player_id BIGINT NOT NULL,
 source_uid CHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 category INT NOT NULL,
 started_at BIGINT NOT NULL,
 eligible TINYINT NOT NULL,
 PRIMARY KEY(player_id,source_uid,category),
 CHECK(category IN (4,7,8) AND started_at>0 AND eligible IN (0,1))
) ENGINE=InnoDB;
-- The destination change, receipt and exact feat-removal intent commit together.
-- A pfile sequence acknowledgement makes replaying removals idempotent.
CREATE TABLE IF NOT EXISTS epic_destiny_respecs (
 player_id BIGINT NOT NULL,
 award_sequence BIGINT NOT NULL,
 purchases TEXT CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 PRIMARY KEY(player_id,award_sequence),
 FOREIGN KEY(player_id) REFERENCES epic_destiny_players(player_id),
 CHECK(award_sequence>0)
) ENGINE=InnoDB;
