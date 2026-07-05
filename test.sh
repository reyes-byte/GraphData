#!/usr/bin/env bash
set -euo pipefail
cmake --build build
BIN=build/graphdata
#builds the sqlite3 binary for testing
rm -f test/fixtures/places-fake-badversion.sqlite
rm -f test/fixtures/places-fake.sqlite
rm -f test/fixtures/places-fake-newer.sqlite
sqlite3 test/fixtures/places-fake-badversion.sqlite < test/fixtures/places-fake-badversion.sql
sqlite3 test/fixtures/places-fake.sqlite < test/fixtures/places-fake.sql
sqlite3 test/fixtures/places-fake-newer.sqlite < test/fixtures/places-fake-newer.sql

FAILS=0
DB=$(mktemp -t graphdata-test.XXXXXX.db)
OUTFILE=$(mktemp -t graphdata-test.XXXXXX.html)
trap 'rm -f "$DB" "$OUTFILE"' EXIT


assert_exit() {
    local expected=$1
    shift

    set +e
    "$@"
    local actual=$? #captures the error
    set -e
    
    if [ "$actual" -eq "$expected" ]; then
        echo "PASS: $*"
    else 
        echo "FAIL: expected $expected, got $actual: $*"
        FAILS=$((FAILS+1))
    fi
}

assert_output_contains() {
    local needle=$1
    shift
    local output
    set +e
    output=$("$@" 2>&1) #stderr stream redirects into stdout, "$@" just means it preserves each word as a seperate word
    set -e
    if [[ "$output" == *"$needle"* ]]; then
        echo "PASS: contains '$needle' : $*"
    else 
        echo  "FAIL: missing '$needle' in output: $*"
        echo " got: $output"
        FAILS=$((FAILS+1))
    fi
}

assert_output_not_contains() {
    local needle=$1
    shift
    local output
    set +e
    output=$("$@" 2>&1) #stderr stream redirects into stdout, "$@" just means it preserves each word as a seperate word
    set -e
    if [[ "$output" != *"$needle"* ]]; then
        echo  "PASS: missing '$needle' in output: $*"
    else 
        echo "FAIL: contains '$needle' : $*"
        echo " got: $output"
        FAILS=$((FAILS+1))
    fi
}

assert_sql_returns() {
    local expected="$1"
    local db="$2"
    local sql="$3"
    local actual
    actual=$(sqlite3 "$db" "$sql")
    if [ "$actual" = "$expected" ]; then 
        echo "PASS: $sql -> '$expected'"
    else 
        echo "FAIL: $sql -> expected '$expected', got '$actual'"
        FAILS=$((FAILS+1))
    fi
}

#test for main
assert_exit 1 "$BIN"
assert_exit 1 "$BIN" --db
assert_exit 1 "$BIN" --db "$DB" #should be return 1
assert_output_contains "usage" "$BIN"
assert_output_contains "usage" "$BIN" --db "$DB" 
assert_output_contains "unknown subcommand: garbage" "$BIN" --db "$DB" "garbage"

#help/version/flag validation (none of these may touch a database)
assert_exit 0 "$BIN" --help
assert_exit 0 "$BIN" help
assert_output_contains "usage" "$BIN" -h
assert_output_contains "import-firefox" "$BIN" help
assert_output_contains "graphdata 0.1.0" "$BIN" --version
assert_exit 1 "$BIN" --bogus list
assert_output_contains "unknown flag: --bogus" "$BIN" --bogus list


#test for cmd_add
assert_exit 0 "$BIN" --db "$DB" add "title text" "https://example.com"
#missing required positional 
assert_exit 1 "$BIN" --db "$DB" add "title only"
assert_exit 1 "$BIN" --db "$DB" add


#test for cmd_list
assert_exit 1 "$BIN" --db "$DB" list "args"
assert_exit 0 "$BIN" --db "$DB" list

"$BIN" --db "$DB" add "test title:" "https://test.url" > /dev/null
assert_output_contains "test title:" "$BIN" --db "$DB" list

## INSERT PATH ---- ARRANGE->ACT->ASSER
sqlite3 "$DB" << 'SQL'
DELETE FROM entries;
DELETE FROM sqlite_sequence WHERE name = 'entries';
SQL

"$BIN" --db "$DB" add "rust ownership" "http://x" > /dev/null
assert_sql_returns "1" "$DB" "SELECT rowid FROM entries_fts WHERE entries_fts MATCH 'rust'"
sqlite3 "$DB" << 'SQL'
DELETE FROM entries;
DELETE FROM sqlite_sequence WHERE name = 'entries';
SQL


#DELETE PATH 
"$BIN" --db "$DB" add "apple juice" "https://a" > /dev/null
id=$(sqlite3 "$DB" "SELECT MAX(id) FROM entries")
sqlite3 "$DB" "DELETE FROM entries WHERE rowid = $id"
assert_sql_returns "" "$DB" "SELECT rowid FROM entries_fts WHERE rowid = $id"
sqlite3 "$DB" << 'SQL' 
DELETE FROM entries;
DELETE FROM sqlite_sequence WHERE name = 'entries';
SQL

#UPDATE PATH
"$BIN" --db "$DB" add "alpha" "https://a" > /dev/null
sqlite3 "$DB" "UPDATE entries SET title = 'beta' WHERE id = 1"
assert_sql_returns "" "$DB" "SELECT rowid FROM entries_fts WHERE entries_fts MATCH 'alpha'"
assert_sql_returns "1" "$DB" "SELECT rowid FROM entries_fts WHERE entries_fts MATCH 'beta'"
sqlite3 "$DB" << 'SQL' 
DELETE FROM entries;
DELETE FROM sqlite_sequence WHERE name = 'entries';
SQL

#Cross Layer consistency
"$BIN" --db "$DB" add "rust ownership" "https://x" > /dev/null
"$BIN" --db "$DB" add "haskell monads" "https://y" > /dev/null
"$BIN" --db "$DB" add "c++ templates" "https://z" > /dev/null

assert_sql_returns "" "$DB" "SELECT e.id FROM entries e LEFT JOIN entries_fts fts ON fts.rowid = e.id WHERE fts.rowid IS NULL"

sqlite3 "$DB" << 'SQL' 
DELETE FROM entries;
DELETE FROM sqlite_sequence WHERE name = 'entries';
SQL

#TEST FOR CMD_SEARCH
"$BIN" --db "$DB" add "rust ownership docs" "https://r" > /dev/null
"$BIN" --db "$DB" add "haskell monads" "https://y" > /dev/null
"$BIN" --db "$DB" add "c++ templates" "https://z" > /dev/null
assert_output_contains "haskell" "$BIN" --db "$DB" search haskell
assert_exit 0 "$BIN" --db "$DB" search python
assert_output_contains 2 "$BIN" --db "$DB" search "haskell monads"
assert_output_contains 2 "$BIN" --db "$DB" search 'haskell*'
assert_output_contains 1 "$BIN" --db "$DB" search 'rust*'

sqlite3 "$DB" << 'SQL' 
DELETE FROM entries;
DELETE FROM sqlite_sequence WHERE name = 'entries';
SQL

#TEST FOR import-firefox (good version of sqlite)
assert_exit 0 "$BIN" --db "$DB" import-firefox test/fixtures/places-fake.sqlite
assert_sql_returns "2" "$DB" "SELECT count(*) FROM entries" # test for NOT NULL

#re-import is idempotent: same file again adds nothing
assert_output_contains "0 entries imported (2 already present)" "$BIN" --db "$DB" import-firefox test/fixtures/places-fake.sqlite
assert_sql_returns "2" "$DB" "SELECT count(*) FROM entries"
assert_sql_returns "2" "$DB" "SELECT count(*) FROM entries WHERE is_auto = 1"

sqlite3 "$DB" << 'SQL' 
DELETE FROM entries;
DELETE FROM sqlite_sequence WHERE name = 'entries';
SQL
#TEST FOR cmd_import_firefox (schema OLDER than the tested minimum -> hard abort)
assert_exit 1 "$BIN" --db "$DB" import-firefox test/fixtures/places-fake-badversion.sqlite
assert_output_contains "Firefox places schema too old: seen 20, need >= 85" "$BIN" --db "$DB" import-firefox test/fixtures/places-fake-badversion.sqlite
assert_sql_returns "0" "$DB" "SELECT count(*) FROM entries"

#TEST FOR cmd_import_firefox (schema NEWER than tested -> warn on stderr but import)
assert_exit 0 "$BIN" --db "$DB" import-firefox test/fixtures/places-fake-newer.sqlite
assert_output_contains "newer than the tested" "$BIN" --db "$DB" import-firefox test/fixtures/places-fake-newer.sqlite
assert_sql_returns "2" "$DB" "SELECT count(*) FROM entries"
#domain extracted at import time
assert_sql_returns "newer1.example" "$DB" "SELECT domain FROM entries WHERE url = 'https://newer1.example'"

sqlite3 "$DB" << 'SQL'
DELETE FROM entries;
DELETE FROM sqlite_sequence WHERE name = 'entries';
SQL

sqlite3 "$DB" << 'SQL' 
DELETE FROM entries;
DELETE FROM sqlite_sequence WHERE name = 'entries';
SQL

sqlite3 "$DB" << 'SQL'
INSERT INTO entries (id, title) VALUES (1, 'cpp + rust article'), (2, 'cpp + algos + python article'), (3,'algos'), (4, 'C programming'), (5, 'Difference between rust and Javascript and C'), (6, 'Haskell');
INSERT INTO tags VALUES (1, 'cpp'), (2, 'rust'), (3, 'algos'), (4, 'python'), (5, 'C'), (6, 'javascript');
INSERT INTO entry_tags VALUES (1, 1), (2,1), (1,2), (2,3), (3,3), (2,4), (4,5), (5,2), (5,6), (5,5);
SQL

#test for entry_tags
assert_sql_returns "" "$DB" "SELECT n FROM tag_counts WHERE entry_id = 6"
assert_sql_returns "3" "$DB" "SELECT n FROM tag_counts WHERE entry_id = 5" 
assert_sql_returns "1" "$DB" "SELECT n FROM tag_counts WHERE entry_id = 4" 
assert_sql_returns "1" "$DB" "SELECT n FROM tag_counts WHERE entry_id = 3"
assert_sql_returns "3" "$DB" "SELECT n FROM tag_counts WHERE entry_id = 2"
assert_sql_returns "2" "$DB" "SELECT n FROM tag_counts WHERE entry_id = 1"

#test for edges 
assert_output_contains "1 | 2 | 2 | 3 | 1 | 0.25"  "$BIN" --db "$DB" edge
assert_output_contains "1 | 5 | 2 | 3 | 1 | 0.25" "$BIN" --db "$DB" edge
assert_output_contains "2 | 3 | 3 | 1 | 1 | 0.333333" "$BIN" --db "$DB" edge
assert_output_contains "4 | 5 | 1 | 3 | 1 | 0.333333" "$BIN" --db "$DB" edge

#test for neighbours (id | title | weight)
assert_exit "1" "$BIN" --db "$DB" neighbour
assert_exit "1" "$BIN" --db "$DB" neighbour 7banana
assert_output_contains "3 | algos | 0.33333" "$BIN" --db "$DB" neighbour 2
assert_output_contains "1 | cpp + rust article | 0.25" "$BIN" --db "$DB" neighbour 2

#test for graph
assert_exit "1" "$BIN" --db "$DB" graph too many args
assert_exit "0" "$BIN" --db "$DB" graph

"$BIN" --db "$DB" add "XSSTEST</script>" "http://x"
"$BIN" --db "$DB" graph "$OUTFILE"
assert_output_contains "XSSTEST\u003c" cat "$OUTFILE"
assert_output_not_contains "XSSTEST</script>" cat "$OUTFILE"


#test for cmd_autotag (keyword tags + domain tags)
sqlite3 "$DB" << 'SQL'
DELETE FROM entries;
DELETE FROM tags;
DELETE FROM entry_tags;
DELETE FROM sqlite_sequence WHERE name = 'entries';
DELETE FROM sqlite_sequence WHERE name = 'tags';
SQL

"$BIN" --db "$DB" add "rust ownership guide" "https://WWW.Blog.Example/a" > /dev/null
"$BIN" --db "$DB" add "ownership in cpp" "https://blog.example/b" > /dev/null
"$BIN" --db "$DB" add "haskell monads" "https://other.example/c" > /dev/null
assert_exit 1 "$BIN" --db "$DB" autotag junk-arg
assert_exit 0 "$BIN" --db "$DB" autotag
#keyword tag: 'ownership' appears in 2 titles (df=2, len>=4)
assert_sql_returns "ownership" "$DB" "SELECT name FROM tags WHERE name = 'ownership'"
#domain tag: www. stripped + lowercased, so both blog.example entries share it
assert_sql_returns "2" "$DB" "SELECT COUNT(*) FROM entry_tags et JOIN tags t ON t.id = et.tag_id WHERE t.name = 'domain:blog.example'"
#singleton domain produces no tag
assert_sql_returns "" "$DB" "SELECT name FROM tags WHERE name = 'domain:other.example'"
#the shared tags materialise as an edge between entries 1 and 2
assert_output_contains "1 | 2" "$BIN" --db "$DB" edge
#idempotent: second run changes nothing
tags_before=$(sqlite3 "$DB" "SELECT COUNT(*) FROM entry_tags")
assert_exit 0 "$BIN" --db "$DB" autotag
assert_sql_returns "$tags_before" "$DB" "SELECT COUNT(*) FROM entry_tags"

#test for cmd_tag
sqlite3 "$DB" << 'SQL'
DELETE FROM entries;
DELETE FROM tags;
DELETE FROM entry_tags;
DELETE FROM sqlite_sequence WHERE name = 'entries';
DELETE FROM sqlite_sequence WHERE name = 'tags';
SQL

"$BIN" --db "$DB" add "rust ownership docs" "https://r" > /dev/null
"$BIN" --db "$DB" add "haskell monads" "https://y" > /dev/null
"$BIN" --db "$DB" add "c++ rust templates" "https://z" > /dev/null

"$BIN" --db "$DB" tag 1 "rust" > /dev/null
"$BIN" --db "$DB" tag 2 "haskell" > /dev/null
"$BIN" --db "$DB" tag 3 "c++"  > /dev/null
"$BIN" --db "$DB" tag 3 "rust" > /dev/null

assert_sql_returns "c++" "$DB" "SELECT name FROM tags WHERE name = 'c++'"
assert_sql_returns "1" "$DB" "SELECT COUNT(*) FROM entry_tags WHERE entry_id = 1 AND tag_id = 1"
assert_sql_returns "1" "$DB" "SELECT n FROM tag_counts WHERE entry_id = 1"


assert_sql_returns "haskell" "$DB" "SELECT name FROM tags WHERE name = 'haskell'"
assert_sql_returns "1" "$DB" "SELECT COUNT(*) FROM entry_tags WHERE entry_id = 2 AND tag_id = 2"
assert_sql_returns "1" "$DB" "SELECT n FROM tag_counts WHERE entry_id = 2"

assert_sql_returns "rust" "$DB" "SELECT name FROM tags WHERE name = 'rust'"
assert_sql_returns "1" "$DB" "SELECT COUNT(*) FROM entry_tags WHERE entry_id = 3 AND tag_id = 1"
assert_sql_returns "1" "$DB" "SELECT COUNT(*) FROM entry_tags WHERE entry_id = 3 AND tag_id = 3"
assert_sql_returns "2" "$DB" "SELECT n FROM tag_counts WHERE entry_id = 3"

#test for cmd_stats (db still holds the 3 tagged entries from the tag block)
assert_exit 1 "$BIN" --db "$DB" stats extra-arg
assert_output_contains "entries:    3" "$BIN" --db "$DB" stats
assert_output_contains "edges:      1" "$BIN" --db "$DB" stats

#test for lifecycle commands: note / show / untag / remove / open
sqlite3 "$DB" << 'SQL'
DELETE FROM entries;
DELETE FROM tags;
DELETE FROM entry_tags;
DELETE FROM sqlite_sequence WHERE name = 'entries';
DELETE FROM sqlite_sequence WHERE name = 'tags';
SQL

"$BIN" --db "$DB" add "lifecycle test" "https://www.life.example/a" > /dev/null
"$BIN" --db "$DB" add "second entry" "https://life.example/b" > /dev/null
"$BIN" --db "$DB" tag 1 "keeper" > /dev/null
"$BIN" --db "$DB" tag 1 "gone" > /dev/null

#note: multi-word without quotes, lands in FTS via the update trigger
assert_exit 1 "$BIN" --db "$DB" note 1
assert_exit 1 "$BIN" --db "$DB" note banana some text
assert_exit 0 "$BIN" --db "$DB" note 1 remember to reread this
assert_sql_returns "remember to reread this" "$DB" "SELECT notes FROM entries WHERE id = 1"
assert_output_contains "1 | lifecycle test" "$BIN" --db "$DB" search reread

#show: detail view with domain, notes, tags
assert_exit 1 "$BIN" --db "$DB" show 99
assert_output_contains "title:   lifecycle test" "$BIN" --db "$DB" show 1
assert_output_contains "domain:  life.example" "$BIN" --db "$DB" show 1
assert_output_contains "notes:   remember to reread this" "$BIN" --db "$DB" show 1
assert_output_contains "keeper" "$BIN" --db "$DB" show 1

#untag: removes the link, keeps the tag row for other entries
assert_exit 0 "$BIN" --db "$DB" untag 1 gone
assert_exit 1 "$BIN" --db "$DB" untag 1 gone
assert_sql_returns "1" "$DB" "SELECT COUNT(*) FROM entry_tags WHERE entry_id = 1"
assert_sql_returns "gone" "$DB" "SELECT name FROM tags WHERE name = 'gone'"

#remove: FK cascade cleans entry_tags, delete trigger cleans FTS
assert_exit 0 "$BIN" --db "$DB" remove 2
assert_exit 1 "$BIN" --db "$DB" remove 2
assert_sql_returns "1" "$DB" "SELECT COUNT(*) FROM entries"
assert_sql_returns "" "$DB" "SELECT rowid FROM entries_fts WHERE rowid = 2"
assert_exit 0 "$BIN" --db "$DB" remove 1
assert_sql_returns "0" "$DB" "SELECT COUNT(*) FROM entry_tags"

#open: only the failure paths (a real open would launch a browser mid-test)
assert_exit 1 "$BIN" --db "$DB" open 99
assert_exit 1 "$BIN" --db "$DB" open banana

#ipv6 hosts keep their address as the domain instead of parsing to garbage
"$BIN" --db "$DB" add "v6 host" "http://[::1]:8080/x" > /dev/null
assert_sql_returns "::1" "$DB" "SELECT domain FROM entries WHERE title = 'v6 host'"


if [ "$FAILS" -gt 0 ]; then
    echo $FAILS
    exit 1
fi
