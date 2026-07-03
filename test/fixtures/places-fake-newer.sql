PRAGMA user_version = 99;

CREATE TABLE IF NOT EXISTS moz_places(
    title LONGVARCHAR,
    url LONGVARCHAR,
    last_visit_date INTEGER,
    frecency INTEGER DEFAULT -1 NOT NULL
);

INSERT INTO moz_places(title, url, last_visit_date, frecency) VALUES ('newer1', 'https://newer1.example', 17777779999, 20757);
INSERT INTO moz_places(title, url, last_visit_date, frecency) VALUES ('newer2', 'https://newer2.example', 17777779995, 20500);
