#pragma once
#include "database.h"


inline constexpr const char* kSchemaSQL = R"(
    CREATE TABLE IF NOT EXISTS entries (
        id          INTEGER PRIMARY KEY AUTOINCREMENT,
        url         TEXT,                           --nullable (not everything is a URL)
        title       TEXT NOT NULL,
        domain      TEXT,                           -- extracted from URL
        source_type TEXT NOT NULL DEFAULT 'article', -- article, video, repo, doc, social, book, podcast
        notes       TEXT,                           -- your personal notes
        created_at  TEXT NOT NULL DEFAULT (datetime('now', 'localtime')),
        consumed_at TEXT,                           -- when you actually read/watched it
        is_auto     INTEGER NOT NULL DEFAULT 0      -- 0 = manual, 1 = auto-imported
    );

    -- Tags (many-to-many)
    CREATE TABLE IF NOT EXISTS tags (
        id   INTEGER PRIMARY KEY AUTOINCREMENT,
        name TEXT NOT NULL UNIQUE
    );

    CREATE TABLE IF NOT EXISTS entry_tags (
        entry_id INTEGER NOT NULL REFERENCES entries(id) ON DELETE CASCADE,
        tag_id   INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,
        PRIMARY KEY (entry_id, tag_id)
    );

    -- the edges view self-joins entry_tags on tag_id; the primary key only
    -- indexes (entry_id, tag_id), so without this the join is a full scan
    -- (~1s at 2k entries, ~10ms with it)
    CREATE INDEX IF NOT EXISTS idx_entry_tags_tag ON entry_tags(tag_id, entry_id);
    
    CREATE VIEW IF NOT EXISTS tag_counts AS 
        SELECT entry_id, COUNT(*) AS n FROM entry_tags GROUP BY entry_id;

    CREATE VIEW IF NOT EXISTS edges AS 
        SELECT a.id AS a_id, b.id AS b_id ,ta.n AS a_count, tb.n AS b_count, 
        COUNT(*) AS intersection, 
        CAST(COUNT(*) AS REAL) / (ta.n + tb.n - COUNT(*)) AS weight 
        FROM entries a
        JOIN entry_tags ea ON ea.entry_id = a.id
        JOIN entry_tags eb ON eb.tag_id = ea.tag_id
        JOIN entries b ON b.id = eb.entry_id 
        JOIN tag_counts AS ta ON ta.entry_id = a.id
        JOIN tag_counts AS tb ON tb.entry_id = b.id
        WHERE a.id < b.id 
        GROUP BY a.id, b.id, ta.n, tb.n;
            

    --title should be indexed
    --notes should be indexed if NOT NULL
    --url should not be indexed: main reasoning is because i need the full url to be given
    --id and created_at no index
    CREATE VIRTUAL TABLE IF NOT EXISTS entries_fts USING fts5(
            title, --FTS5 virtual tables do not accept column types orr constraint   
            notes,   
            content='entries',
            content_rowid='id',
            tokenize='unicode61'
    );

    --manual sync with triggers
    CREATE TRIGGER IF NOT EXISTS entries_insert AFTER INSERT ON entries BEGIN 
        INSERT INTO entries_fts(rowid, title, notes)
        VALUES (new.id, new.title, new.notes);
    END;

    CREATE TRIGGER IF NOT EXISTS entries_delete AFTER DELETE ON entries BEGIN
        INSERT INTO entries_fts(entries_fts, rowid, title, notes)
        VALUES('delete', old.id, old.title, old.notes);
    END;

    CREATE TRIGGER IF NOT EXISTS entries_update AFTER UPDATE ON entries BEGIN 
        INSERT INTO entries_fts(entries_fts, rowid, title, notes)
        VALUES('delete', old.id, old.title, old.notes);
        INSERT INTO entries_fts(rowid, title, notes)
        VALUES (new.id, new.title, new.notes);
    END;
)";



void init_schema(SQLite3DB& db);
