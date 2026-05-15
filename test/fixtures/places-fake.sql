PRAGMA user_version = 85;

CREATE TABLE IF NOT EXISTS moz_places(
    title LONGVARCHAR,
    url LONGVARCHAR,
    last_visit_date INTEGER,
    frecency INTEGER DEFAULT -1 NOT NULL
);


INSERT INTO moz_places(title, url, last_visit_date, frecency) VALUES ('example1', 'example1.com.sg', 17777779999, 20757);
INSERT INTO moz_places(title, url, last_visit_date, frecency) VALUES ('example2', 'example2.com.sg', 17777779995, 100);
INSERT INTO moz_places(title, url, last_visit_date, frecency) VALUES ('example3', NULL, 17777779998, 20666);
INSERT INTO moz_places(title, url, last_visit_date, frecency) VALUES (NULL, 'example4.com.sg', 17777779949, 20555);

