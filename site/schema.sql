-- The playtest site's tables. The limits stand here too, so that posts arriving together cannot slip past them.

CREATE TABLE IF NOT EXISTS comments (
    id INTEGER PRIMARY KEY AUTOINCREMENT, at INTEGER NOT NULL,
    name TEXT NOT NULL, text TEXT NOT NULL, version INTEGER NOT NULL, -- version 0: none was out yet
    width INTEGER, height INTEGER                                      -- of the picture, or nothing
) STRICT;

CREATE TABLE IF NOT EXISTS pictures (
    id INTEGER PRIMARY KEY, -- the comment's
    type TEXT NOT NULL, data TEXT NOT NULL -- base64: D1 hands other bytes back as a list of numbers
) STRICT;

-- For the owner only. Nothing in the other tables points here.
CREATE TABLE IF NOT EXISTS testers (
    id INTEGER PRIMARY KEY AUTOINCREMENT, email TEXT NOT NULL UNIQUE COLLATE NOCASE, name TEXT NOT NULL,
    comments INTEGER NOT NULL, first INTEGER NOT NULL, last INTEGER NOT NULL
) STRICT;

-- One row for a day: who (a scrambled address) posted, and which form it was, so a form sent twice is one comment.
CREATE TABLE IF NOT EXISTS posts (
    form TEXT PRIMARY KEY, who TEXT NOT NULL, at INTEGER NOT NULL, comment INTEGER,
    in_hour INTEGER NOT NULL, in_day INTEGER NOT NULL,
    CONSTRAINT hour CHECK (in_hour <= 5), CONSTRAINT day CHECK (in_day <= 200)
) STRICT;
CREATE INDEX IF NOT EXISTS posts_at ON posts (at);

-- Sign-ins with a wrong password, for 15 minutes.
CREATE TABLE IF NOT EXISTS tries (
    who TEXT NOT NULL, at INTEGER NOT NULL, number INTEGER NOT NULL, CONSTRAINT wait CHECK (number <= 5)
) STRICT;

-- version (the newest one known), paused, salt
CREATE TABLE IF NOT EXISTS notes (key TEXT PRIMARY KEY, value TEXT NOT NULL, at INTEGER NOT NULL) STRICT;
