-- Durable acquisition intent; native spell queues are checkpointed separately.
CREATE TABLE IF NOT EXISTS epic_destiny_archmage_slots (
 player_id BIGINT NOT NULL,
 award_sequence BIGINT NOT NULL,
 casting_class INT NOT NULL,
 PRIMARY KEY(player_id,award_sequence),
 FOREIGN KEY(player_id) REFERENCES epic_destiny_players(player_id),
 CHECK(award_sequence > 0),
 CHECK(casting_class >= 0 AND casting_class < 38)
) ENGINE=InnoDB;
