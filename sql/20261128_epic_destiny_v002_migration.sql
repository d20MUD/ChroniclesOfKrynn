-- Phase 6 write-ahead journal. Apply only where the original destiny schema exists.
-- The exact original player file permits recovery after an interrupted conversion.
CREATE TABLE IF NOT EXISTS epic_destiny_migrations (
 player_id BIGINT NOT NULL PRIMARY KEY,
 source_race INT NOT NULL,
 target_race INT NOT NULL,
 original_pfile MEDIUMBLOB NOT NULL,
 state ENUM('pending','complete') NOT NULL DEFAULT 'pending',
 created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
 completed_at TIMESTAMP NULL DEFAULT NULL,
 CONSTRAINT ed_migration_source CHECK (source_race IN (45,46)),
 CONSTRAINT ed_migration_target CHECK (target_race IN (0,29)),
 CONSTRAINT ed_migration_owner FOREIGN KEY(player_id) REFERENCES epic_destiny_players(player_id)
) ENGINE=InnoDB;
