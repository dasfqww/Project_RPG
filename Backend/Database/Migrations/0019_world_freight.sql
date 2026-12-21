-- One locked aggregate per road. Records contain no account or character information.
CREATE TABLE IF NOT EXISTS world_freight (
    world_id text NOT NULL,
    route_id text NOT NULL,
    revision bigint NOT NULL CHECK (revision > 0),
    journal jsonb NOT NULL CHECK (jsonb_typeof(journal) = 'object'),
    PRIMARY KEY (world_id, route_id)
);
