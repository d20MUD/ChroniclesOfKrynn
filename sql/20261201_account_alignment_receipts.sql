-- Journal account XP purchases until the character-file checkpoint completes.
CREATE TABLE IF NOT EXISTS account_alignment_receipts (
 player_id BIGINT NOT NULL PRIMARY KEY,
 account_id INT NOT NULL,
 target_alignment INT NOT NULL,
 state ENUM('pending','complete') NOT NULL,
 updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP
) ENGINE=InnoDB;
