#include "commands.h"
#include <fstream>
#include <cstring>
#include <stdexcept>
#include <nlohmann/json.hpp>
#include <iostream>
#include <string>
#include "template.h"
#include "d3_embed.h"
#include <vector>
#include <cmath>
#include <cctype>
#include <algorithm>
#include <filesystem>
#include <unordered_set>
#include <unistd.h>

//for the TUI

#include "ftxui/component/component.hpp"  // for MenuEntry, Renderer, Vertical
#include "ftxui/component/component_base.hpp"      // for ComponentBase
#include "ftxui/component/screen_interactive.hpp"  // for ScreenInteractive
#include "ftxui/dom/elements.hpp"  // for operator|, Element, separator, text, hbox, size, frame, color, vbox, HEIGHT, LESS_THAN, bold, border, inverted

using namespace ftxui;

struct Entry{
    int id;
    std::string title;
    double x;
    double y;
}; //used for cmd_tui

//-------------------

constexpr int EXPECTED_PLACES_SCHEMA_VERSION = 85;

inline void check_sqlite(int rc, sqlite3* db, const char *op) {
    if (rc != SQLITE_OK) {
        throw std::runtime_error(std::string(op) + ": " + sqlite3_errmsg(db) + "\n");
    }
}

// "https://user@www.Example.com:8080/path" -> "example.com"; "" if no host
static std::string url_domain(std::string_view url) {
    auto scheme = url.find("://");
    if (scheme == std::string_view::npos) return {};
    std::string_view host = url.substr(scheme + 3);
    if (auto slash = host.find('/'); slash != std::string_view::npos) host = host.substr(0, slash);
    if (auto at = host.rfind('@'); at != std::string_view::npos) host = host.substr(at + 1);
    if (host.starts_with('[')) { // IPv6 literal "[::1]:8080" -- ':' is part of the address
        auto rb = host.find(']');
        if (rb == std::string_view::npos) return {};
        host = host.substr(1, rb - 1);
    } else if (auto colon = host.find(':'); colon != std::string_view::npos) {
        host = host.substr(0, colon);
    }
    std::string out(host);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c){ return std::tolower(c); });
    if (out.starts_with("www.")) out.erase(0, 4); //after lowercasing, so WWW. is caught too
    return out;
}

// strict "whole token is a decimal int" -- strtol alone accepts "7banana"
static bool parse_id(const char* s, long& out) {
    char* end;
    out = strtol(s, &end, 10);
    return *s != '\0' && *end == '\0';
}


int cmd_add(std::span<char *> args, SQLite3DB& db) { 
    
    if (args.size() < 2) {
        return EXIT_FAILURE;
    }
    int rc;
    sqlite3_stmt *raw = nullptr;
    const char *sql = "INSERT INTO entries (title, url, domain) VALUES (?, ?, ?)";

    //prepare sql statement
    rc = sqlite3_prepare_v2(db.raw(), sql, -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
    //--------------BIND------------------------------
    rc = sqlite3_bind_text(stmt.get(), 1, args[0] ,-1, SQLITE_STATIC); //title
    check_sqlite(rc, db.raw(), "bind");

    rc = sqlite3_bind_text(stmt.get(), 2, args[1] ,-1, SQLITE_STATIC); //url
    check_sqlite(rc, db.raw(), "bind");

    std::string domain = url_domain(args[1]); //derived here so autotag's domain pass sees manual adds too
    if (domain.empty())
        rc = sqlite3_bind_null(stmt.get(), 3);
    else
        rc = sqlite3_bind_text(stmt.get(), 3, domain.c_str(), -1, SQLITE_STATIC);
    check_sqlite(rc, db.raw(), "bind");
    //-----------------STEP---------------------
    rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_DONE) {                    
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()));                         }                                           
         

    return EXIT_SUCCESS;
}
int cmd_list(std::span<char *> args, SQLite3DB& db){ 


    if (args.size() != 0){
        return EXIT_FAILURE;
    }
    int rc;
    sqlite3_stmt *raw = nullptr;
    const char *sql = "SELECT id, title, url FROM entries ORDER BY id";

    //prepare sql statement
    rc = sqlite3_prepare_v2(db.raw(), sql, -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
       
    //-----------------STEP---------------------
    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        int id = sqlite3_column_int(stmt.get(), 0);
        const char *title = (const char*)sqlite3_column_text(stmt.get(), 1);
        const char* url = (const char*)sqlite3_column_text(stmt.get(), 2); 
        std::cout << id << " | " << title << " | " << url << "\n";
    }
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }

    return EXIT_SUCCESS;
}

int cmd_search(std::span<char *> args, SQLite3DB& db){ 
    if (args.size() != 1) { //each call gets at least one query
        return EXIT_FAILURE;
    } 
    int rc;
    sqlite3_stmt *raw = nullptr;
    const char *sql = "SELECT e.id, e.title, e.url FROM entries e JOIN entries_fts fts ON fts.rowid = e.id WHERE entries_fts MATCH ? ORDER by rank;";
   
    /*----------PREPARE------------*/
    rc = sqlite3_prepare_v2(db.raw(), sql, -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
    /*-----------BIND-------------*/
    rc = sqlite3_bind_text(stmt.get(), 1, args[0], -1, SQLITE_STATIC); //ARGS[0] IS IN argv, valid for the rest of main
    check_sqlite(rc, db.raw(), "bind");
    
    /*---------STEP-LOOP------------*/

    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        int id = sqlite3_column_int(stmt.get(), 0);
        const char * title = (const char*)sqlite3_column_text(stmt.get(), 1);
        const char* url = (const char*)sqlite3_column_text(stmt.get(), 2);
        std::cout << id << " | " << title << " | " << (url ? url : "") << "\n";
    }
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step ") + sqlite3_errmsg(db.raw()));
    }
    
    /*---------FINALIZE-------------*/
    //RAII handles it
    return EXIT_SUCCESS;
 
}

// newest places.sqlite across every profile dir Firefox uses on Linux
// (classic ~/.mozilla and the XDG layout)
static std::filesystem::path find_places_sqlite() {
    namespace fs = std::filesystem;
    std::vector<fs::path> roots;
    if (const char* home = std::getenv("HOME")) {
        roots.push_back(fs::path(home) / ".mozilla/firefox");
        if (const char* xdg = std::getenv("XDG_CONFIG_HOME"))
            roots.push_back(fs::path(xdg) / "mozilla/firefox");
        else
            roots.push_back(fs::path(home) / ".config/mozilla/firefox");
    }
    fs::path best;
    fs::file_time_type best_time{};
    for (const auto& root : roots) {
        std::error_code ec;
        for (fs::directory_iterator it(root, ec), end; it != end && !ec; it.increment(ec)) {
            fs::path candidate = it->path() / "places.sqlite";
            std::error_code ec2;
            auto t = fs::last_write_time(candidate, ec2);
            if (ec2) continue;
            if (best.empty() || t > best_time) { best = candidate; best_time = t; }
        }
    }
    if (best.empty())
        throw std::runtime_error(
            "no Firefox profile found under ~/.mozilla/firefox or "
            "~/.config/mozilla/firefox -- pass the path to places.sqlite explicitly");
    return best;
}

struct TempDir { // owns a scratch dir for the profile snapshot
    std::filesystem::path path;
    ~TempDir() {
        if (!path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    }
};

int cmd_import_firefox(std::span<char *> args, SQLite3DB &db){
    if (args.size() > 1) {
        return EXIT_FAILURE;
    }
    namespace fs = std::filesystem;

    TempDir tmp;
    fs::path places;
    bool snapshot = args.empty();
    if (snapshot) {
        // Firefox holds places.sqlite WAL-locked while running (even
        // sqlite3 .backup fails), but copying the db together with its
        // -wal and -shm gives a snapshot a fresh connection can replay.
        fs::path live = find_places_sqlite();
        tmp.path = fs::temp_directory_path() / ("graphdata-places-" + std::to_string(::getpid()));
        fs::create_directories(tmp.path);
        for (const char* suffix : {"", "-wal", "-shm"}) {
            fs::path src = live;
            src += suffix;
            if (fs::exists(src)) fs::copy_file(src, tmp.path / src.filename());
        }
        places = tmp.path / live.filename();
        std::cerr << "importing from " << live << "\n";
    } else {
        places = args[0];
    }

    // Our private snapshot opens read-write so SQLite may replay the copied
    // WAL; a user-supplied path is opened read-only and never touched.
    int rc;
    SQLite3DB uv_db(places.string(),
                    snapshot ? (SQLITE_OPEN_READWRITE) : SQLITE_OPEN_READONLY);
    int user_version = -1;
   
//----GET PRAGMA user_version ROW ---------------
//compare and abort on mismatch
{
    sqlite3_stmt *raw = nullptr;
    const char *sql = "PRAGMA user_version";
    rc = sqlite3_prepare_v2(uv_db.raw(), sql, -1, &raw, NULL); 
    check_sqlite(rc, uv_db.raw(), "prepare");
    StmtPtr stmt(raw);
       
    //-----------------STEP---------------------
    rc = sqlite3_step(stmt.get()); 
    if (rc != SQLITE_ROW) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(uv_db.raw()) + "\n");
    }
    user_version = sqlite3_column_int(stmt.get(), 0); 
 
    //compare schema versions: the columns we read (title, url, last_visit_date,
    //frecency) have been stable for years, so treat EXPECTED_..._VERSION as a
    //MINIMUM -- abort only if the snapshot is older, warn (don't break) if newer.
    if (user_version < EXPECTED_PLACES_SCHEMA_VERSION) {
        throw std::runtime_error("Firefox places schema too old: seen " +
                                std::to_string(user_version) + ", need >= " +
                                std::to_string(EXPECTED_PLACES_SCHEMA_VERSION));
    }
    if (user_version > EXPECTED_PLACES_SCHEMA_VERSION) {
        std::cerr << "warning: Firefox places schema v" << user_version
                  << " is newer than the tested v" << EXPECTED_PLACES_SCHEMA_VERSION
                  << "; importing the stable moz_places columns anyway\n";
    }
}//stmt is finalised here

//PREPARE SELECT on the snapshot; Prepare INSERT on yours
    sqlite3_stmt *select_raw = nullptr;
    const char* select_sql =  "SELECT title, url, last_visit_date FROM moz_places "
                              "WHERE url is NOT NULL AND frecency > 100 ORDER BY frecency DESC";
    rc = sqlite3_prepare_v2(uv_db.raw(), select_sql, -1, &select_raw, NULL);
    check_sqlite(rc, uv_db.raw(), "prepare");
    StmtPtr select_stmt(select_raw);

    //INSERT -- the WHERE NOT EXISTS on url makes re-imports a no-op per row,
    //so pulling fresh history into an existing db only adds what's new
    sqlite3_stmt *insert_raw = nullptr;
    const char* insert_sql =
        "INSERT INTO entries (title, url, domain, created_at, is_auto) "
        "SELECT ?1, ?2, ?3, datetime(?4/1000000, 'unixepoch', 'localtime'), 1 "
        "WHERE NOT EXISTS (SELECT 1 FROM entries WHERE url = ?2)";
    rc = sqlite3_prepare_v2(db.raw(), insert_sql, -1, &insert_raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr insert_stmt(insert_raw);

//Step the SELECT, bind/step the INSERT per row
//BEGIN TRANSACTION on my databse
    rc = sqlite3_exec(db.raw(), "BEGIN TRANSACTION", nullptr,nullptr, nullptr);
    check_sqlite(rc, db.raw(), "exec");

//SELECT AND BIND
    //step (wrap it in a try catch lopop to ensure Atomic Fast Universal property)
    try {
    int inserted = 0, skipped = 0;
        while ((rc = sqlite3_step(select_stmt.get())) == SQLITE_ROW) {
            const char * title = (const char*)sqlite3_column_text(select_stmt.get(), 0);
            const char* url = (const char*)sqlite3_column_text(select_stmt.get(), 1);
            int64_t last_visit_date = sqlite3_column_int64(select_stmt.get(), 2);
            std::string domain = url_domain(url ? url : "");

            //bind text to main database
            rc = sqlite3_bind_text(insert_stmt.get(), 1, (title ? title: ""), -1, SQLITE_TRANSIENT);
            check_sqlite(rc, db.raw(), "bind");
            rc = sqlite3_bind_text(insert_stmt.get(), 2, url, -1, SQLITE_TRANSIENT);
            check_sqlite(rc, db.raw(), "bind");
            if (domain.empty())
                rc = sqlite3_bind_null(insert_stmt.get(), 3);
            else
                rc = sqlite3_bind_text(insert_stmt.get(), 3, domain.c_str(), -1, SQLITE_TRANSIENT);
            check_sqlite(rc, db.raw(), "bind");
            rc = sqlite3_bind_int64(insert_stmt.get(), 4, last_visit_date);
            check_sqlite(rc, db.raw(), "bind");

            //step if successful
            rc = sqlite3_step(insert_stmt.get()); //executes
            if (rc != SQLITE_DONE) {
                throw std::runtime_error(std::string("step ") + sqlite3_errmsg(db.raw()));
            }
            // WHERE NOT EXISTS means "no row inserted" is the dedupe firing
            if (sqlite3_changes(db.raw()) > 0) ++inserted; else ++skipped;
            rc = sqlite3_reset(insert_stmt.get());//rewinds VM so we can step again
        }
        if (rc != SQLITE_DONE) {
            throw std::runtime_error(std::string("step ") + sqlite3_errmsg(db.raw()));
        }

        rc = sqlite3_exec(db.raw(), "COMMIT", nullptr, nullptr, nullptr);
        check_sqlite(rc, db.raw(), "exec");
        std::cout << inserted << " entries imported (" << skipped
                  << " already present)\n";

    } catch(std::exception& e) {
        sqlite3_exec(db.raw(), "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
 
    //finalize
    return EXIT_SUCCESS;
}

// Keyword edges: turn the FTS5 title tokens into tags, so entries that share a
// word share a tag -> share an edge (via the existing `edges` view). Reuses the
// fts5vocab table over entries_fts, so tokenisation matches search exactly.
//   df in [2,25]  -> drop singletons (no edge) and generic noise (google/search)
//   length >= 4   -> drop short noise words
//   cap 8/keyword -> stop a common word from forming one giant clique
static const char* kKeywordTagSQL = R"SQL(
DROP TABLE IF EXISTS kw_vocab;
CREATE VIRTUAL TABLE kw_vocab USING fts5vocab('entries_fts','instance');

INSERT OR IGNORE INTO tags(name)
SELECT term FROM (
    SELECT term, COUNT(DISTINCT doc) df
    FROM kw_vocab WHERE col='title' AND length(term) >= 4
    GROUP BY term
)
WHERE df BETWEEN 2 AND 25
  AND term NOT IN ('this','that','have','will','also','when','were','they',
                   'there','your','from','what','does','with','http','https',
                   'html','www','about','only','into','more','using','tutorial');

WITH pairs AS (
    SELECT DISTINCT kw_vocab.doc AS eid, t.id AS tid
    FROM kw_vocab JOIN tags t ON t.name = kw_vocab.term
    WHERE kw_vocab.col = 'title'
),
capped AS (
    SELECT eid, tid, ROW_NUMBER() OVER (PARTITION BY tid ORDER BY eid DESC) AS rn
    FROM pairs
)
INSERT OR IGNORE INTO entry_tags(entry_id, tag_id)
SELECT eid, tid FROM capped WHERE rn <= 8;

DROP TABLE kw_vocab;
)SQL";

// Domain edges: entries from the same site share a 'domain:' tag. Only
// domains with >= 2 entries produce a tag (a singleton has no edge), and
// each domain is capped to its 8 newest entries -- a 300-page site would
// otherwise become a 300-clique of ~45k meaningless edges.
static const char* kDomainTagSQL = R"SQL(
INSERT OR IGNORE INTO tags(name)
SELECT 'domain:' || domain FROM entries
WHERE domain IS NOT NULL AND domain != ''
GROUP BY domain HAVING COUNT(*) >= 2;

WITH capped AS (
    SELECT e.id AS eid, t.id AS tid,
           ROW_NUMBER() OVER (PARTITION BY t.id ORDER BY e.id DESC) AS rn
    FROM entries e JOIN tags t ON t.name = 'domain:' || e.domain
)
INSERT OR IGNORE INTO entry_tags(entry_id, tag_id)
SELECT eid, tid FROM capped WHERE rn <= 8;
)SQL";

// entries.domain backfill for rows that predate domain-aware import/add
static void backfill_domains(SQLite3DB& db) {
    int rc;
    sqlite3_stmt* sel_raw = nullptr;
    rc = sqlite3_prepare_v2(db.raw(),
        "SELECT id, url FROM entries WHERE domain IS NULL AND url IS NOT NULL",
        -1, &sel_raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr sel(sel_raw);

    sqlite3_stmt* upd_raw = nullptr;
    rc = sqlite3_prepare_v2(db.raw(),
        "UPDATE entries SET domain = ? WHERE id = ?", -1, &upd_raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr upd(upd_raw);

    rc = sqlite3_exec(db.raw(), "BEGIN TRANSACTION", nullptr, nullptr, nullptr);
    check_sqlite(rc, db.raw(), "exec");
    try {
        while ((rc = sqlite3_step(sel.get())) == SQLITE_ROW) {
            int id = sqlite3_column_int(sel.get(), 0);
            const char* url = (const char*)sqlite3_column_text(sel.get(), 1);
            std::string domain = url_domain(url ? url : "");
            if (domain.empty()) continue;

            rc = sqlite3_bind_text(upd.get(), 1, domain.c_str(), -1, SQLITE_TRANSIENT);
            check_sqlite(rc, db.raw(), "bind");
            rc = sqlite3_bind_int(upd.get(), 2, id);
            check_sqlite(rc, db.raw(), "bind");
            rc = sqlite3_step(upd.get());
            if (rc != SQLITE_DONE) {
                throw std::runtime_error(std::string("step ") + sqlite3_errmsg(db.raw()));
            }
            sqlite3_reset(upd.get());
        }
        if (rc != SQLITE_DONE) {
            throw std::runtime_error(std::string("step ") + sqlite3_errmsg(db.raw()));
        }
        rc = sqlite3_exec(db.raw(), "COMMIT", nullptr, nullptr, nullptr);
        check_sqlite(rc, db.raw(), "exec");
    } catch (std::exception&) {
        sqlite3_exec(db.raw(), "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

int cmd_autotag(std::span<char *> args, SQLite3DB& db) {
    if (!args.empty()) return EXIT_FAILURE;

    backfill_domains(db);

    for (const char* sql : {kKeywordTagSQL, kDomainTagSQL}) {
        char* errmsg = nullptr;
        int rc = sqlite3_exec(db.raw(), sql, nullptr, nullptr, &errmsg);
        if (rc != SQLITE_OK) {
            std::string msg = errmsg ? errmsg : "autotag failed";
            sqlite3_free(errmsg);
            throw std::runtime_error("autotag: " + msg);
        }
    }

    // report what we built (additive: INSERT OR IGNORE, so re-running is a no-op)
    sqlite3_stmt* raw = nullptr;
    int rc = sqlite3_prepare_v2(db.raw(),
        "SELECT (SELECT COUNT(*) FROM tags), (SELECT COUNT(*) FROM entry_tags), "
        "(SELECT COUNT(*) FROM edges)", -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
    if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
        std::cout << sqlite3_column_int(stmt.get(), 0) << " tags, "
                  << sqlite3_column_int(stmt.get(), 1) << " entry-tags, "
                  << sqlite3_column_int(stmt.get(), 2) << " edges\n";
    }
    return EXIT_SUCCESS;
}

int cmd_tag(std::span<char *> args, SQLite3DB& db) {
    if (args.size() != 2) {
        return EXIT_FAILURE;
    }
//--------------------------------------
//----------insert name into tags eg. cpp 
    int rc;
    sqlite3_stmt *raw = nullptr;
    const char *sql = "INSERT OR IGNORE INTO tags (name) VALUES (?)";
    
    rc = sqlite3_prepare_v2(db.raw(), sql, -1, &raw, nullptr);
    check_sqlite(rc, db.raw(), "prepare");
    //prepare
    StmtPtr stmt(raw);

    rc = sqlite3_bind_text(stmt.get(), 1, args[1], -1, SQLITE_STATIC);
    check_sqlite(rc, db.raw(), "bind");

    rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_DONE) {                    
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()));                         }
//----------------------------------------------------
//------------get id which is auto increment eg. 1, 2 , 3
    int tag_id;
    const char *select_sql = "SELECT id FROM tags WHERE name = ?";
    sqlite3_stmt *select_raw = nullptr;
    //prepare sql statement
    rc = sqlite3_prepare_v2(db.raw(), select_sql, -1, &select_raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt_select(select_raw);

    //bind
    rc = sqlite3_bind_text(stmt_select.get(), 1, args[1], -1, SQLITE_STATIC);
    check_sqlite(rc, db.raw(), "bind");

//insert into entry_tags
    const char *insert_sql = "INSERT OR IGNORE INTO entry_tags (entry_id, tag_id) VALUES (?, ?)";
    sqlite3_stmt *insert_raw = nullptr;
    
    rc = sqlite3_prepare_v2(db.raw(), insert_sql, -1, &insert_raw, nullptr);
    check_sqlite(rc, db.raw(), "prepare");
    //prepare
    StmtPtr stmt_insert(insert_raw);


       
    //-----------------STEP---------------------
    //step once and then get tag_id
    rc = sqlite3_step(stmt_select.get());
    if (rc != SQLITE_ROW) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }
    tag_id = sqlite3_column_int(stmt_select.get(), 0);
    
//-------------------------------------------------
//insert into entry_tags

    rc = sqlite3_bind_int(stmt_insert.get(), 1, std::stoi(args[0]));
    check_sqlite(rc, db.raw(), "bind");
    rc = sqlite3_bind_int(stmt_insert.get(), 2, tag_id);
    check_sqlite(rc, db.raw(), "bind");

    rc = sqlite3_step(stmt_insert.get());
    if (rc != SQLITE_DONE) {                    
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()));                        
    }

    return EXIT_SUCCESS;
}


int cmd_edge(std::span<char *> args, SQLite3DB& db) {
    if (args.size() != 0){
        return EXIT_FAILURE;
    }
    int rc;
    sqlite3_stmt *raw = nullptr;
    const char *sql = "SELECT a_id, b_id, a_count, b_count, intersection, weight FROM edges ORDER BY weight DESC";

    //prepare sql statement
    rc = sqlite3_prepare_v2(db.raw(), sql, -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
       
    //-----------------STEP---------------------
    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        int a_id = sqlite3_column_int(stmt.get(), 0);
        int b_id = sqlite3_column_int(stmt.get(), 1);
        int a_count = sqlite3_column_int(stmt.get(), 2);
        int b_count = sqlite3_column_int(stmt.get(), 3);
        int intersection = sqlite3_column_int(stmt.get(), 4);
        double weight = sqlite3_column_double(stmt.get(), 5); 
        std::cout << a_id << " | " << b_id << " | " << a_count << " | " << b_count << " | " << intersection << " | "<< weight << "\n";
    }
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }

    return EXIT_SUCCESS;
}

int cmd_neighbours(std::span<char *> args, SQLite3DB& db){
    if (args.size() != 1) {
        return EXIT_FAILURE;
    }
    //guard against args that are not ints
    long x;
    if (!parse_id(args[0], x)) {
        return EXIT_FAILURE;
    }
    int rc;
    // subquery materialises the CASE'd id so it can JOIN back to entries for the title
    const char *sql =
        "SELECT n.neighbour, e.title, n.weight "
        "FROM (SELECT CASE WHEN a_id = ? THEN b_id ELSE a_id END AS neighbour, weight "
        "      FROM edges WHERE a_id = ? OR b_id = ?) AS n "
        "JOIN entries e ON e.id = n.neighbour ORDER BY n.weight DESC";
    sqlite3_stmt *raw = nullptr;

    //------PREPARE--------
    rc = sqlite3_prepare_v2(db.raw(), sql, -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);

    //-------BIND----------
    rc = sqlite3_bind_int(stmt.get(), 1, x);
    check_sqlite(rc, db.raw(), "bind");
    rc = sqlite3_bind_int(stmt.get(), 2, x);
    check_sqlite(rc, db.raw(), "bind");
    rc = sqlite3_bind_int(stmt.get(), 3, x);
    check_sqlite(rc, db.raw(), "bind");

    //-------STEP-----------
    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        int neighbour = sqlite3_column_int(stmt.get(), 0);
        const char* title = (const char*)sqlite3_column_text(stmt.get(), 1);
        double weight = sqlite3_column_double(stmt.get(), 2);
        std::cout << neighbour << " | " << (title ? title : "") << " | " << weight << '\n';
    }
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }
    return EXIT_SUCCESS;
}

int cmd_remove(std::span<char *> args, SQLite3DB& db) {
    if (args.size() != 1) return EXIT_FAILURE;
    long id;
    if (!parse_id(args[0], id)) return EXIT_FAILURE;

    int rc;
    sqlite3_stmt *raw = nullptr;
    // entry_tags rows go via ON DELETE CASCADE; the FTS row via the delete trigger
    rc = sqlite3_prepare_v2(db.raw(), "DELETE FROM entries WHERE id = ?", -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
    rc = sqlite3_bind_int(stmt.get(), 1, id);
    check_sqlite(rc, db.raw(), "bind");
    rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }
    if (sqlite3_changes(db.raw()) == 0) {
        std::cerr << "no such entry: " << id << "\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

int cmd_untag(std::span<char *> args, SQLite3DB& db) {
    if (args.size() != 2) return EXIT_FAILURE;
    long id;
    if (!parse_id(args[0], id)) return EXIT_FAILURE;

    int rc;
    sqlite3_stmt *raw = nullptr;
    rc = sqlite3_prepare_v2(db.raw(),
        "DELETE FROM entry_tags WHERE entry_id = ? "
        "AND tag_id = (SELECT id FROM tags WHERE name = ?)", -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
    rc = sqlite3_bind_int(stmt.get(), 1, id);
    check_sqlite(rc, db.raw(), "bind");
    rc = sqlite3_bind_text(stmt.get(), 2, args[1], -1, SQLITE_STATIC);
    check_sqlite(rc, db.raw(), "bind");
    rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }
    if (sqlite3_changes(db.raw()) == 0) {
        std::cerr << "entry " << id << " does not have tag '" << args[1] << "'\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS; //the tag row itself stays: other entries may use it
}

int cmd_note(std::span<char *> args, SQLite3DB& db) {
    if (args.size() < 2) return EXIT_FAILURE;
    long id;
    if (!parse_id(args[0], id)) return EXIT_FAILURE;

    // join the remaining words so quoting is optional: note 7 my thoughts here
    std::string text;
    for (size_t i = 1; i < args.size(); ++i) {
        if (i > 1) text += ' ';
        text += args[i];
    }

    int rc;
    sqlite3_stmt *raw = nullptr;
    // the update trigger re-syncs entries_fts, so notes are instantly searchable
    rc = sqlite3_prepare_v2(db.raw(),
        "UPDATE entries SET notes = ? WHERE id = ?", -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
    rc = sqlite3_bind_text(stmt.get(), 1, text.c_str(), -1, SQLITE_STATIC);
    check_sqlite(rc, db.raw(), "bind");
    rc = sqlite3_bind_int(stmt.get(), 2, id);
    check_sqlite(rc, db.raw(), "bind");
    rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }
    if (sqlite3_changes(db.raw()) == 0) {
        std::cerr << "no such entry: " << id << "\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

int cmd_show(std::span<char *> args, SQLite3DB& db) {
    if (args.size() != 1) return EXIT_FAILURE;
    long id;
    if (!parse_id(args[0], id)) return EXIT_FAILURE;

    int rc;
    sqlite3_stmt *raw = nullptr;
    rc = sqlite3_prepare_v2(db.raw(),
        "SELECT title, url, domain, notes, created_at, is_auto FROM entries WHERE id = ?",
        -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
    rc = sqlite3_bind_int(stmt.get(), 1, id);
    check_sqlite(rc, db.raw(), "bind");
    rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_DONE) {
        std::cerr << "no such entry: " << id << "\n";
        return EXIT_FAILURE;
    }
    if (rc != SQLITE_ROW) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }
    auto col = [&](int i) {
        const char* s = (const char*)sqlite3_column_text(stmt.get(), i);
        return s ? s : "";
    };
    std::cout << "id:      " << id << "\n"
              << "title:   " << col(0) << "\n"
              << "url:     " << col(1) << "\n"
              << "domain:  " << col(2) << "\n"
              << "added:   " << col(4) << "\n"
              << "source:  " << (sqlite3_column_int(stmt.get(), 5) ? "auto-imported" : "manual") << "\n";
    if (sqlite3_column_type(stmt.get(), 3) != SQLITE_NULL)
        std::cout << "notes:   " << col(3) << "\n";

    sqlite3_stmt *tag_raw = nullptr;
    rc = sqlite3_prepare_v2(db.raw(),
        "SELECT GROUP_CONCAT(t.name, ', ') FROM tags t "
        "JOIN entry_tags et ON et.tag_id = t.id WHERE et.entry_id = ?", -1, &tag_raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr tag_stmt(tag_raw);
    rc = sqlite3_bind_int(tag_stmt.get(), 1, id);
    check_sqlite(rc, db.raw(), "bind");
    if (sqlite3_step(tag_stmt.get()) == SQLITE_ROW &&
        sqlite3_column_type(tag_stmt.get(), 0) != SQLITE_NULL) {
        std::cout << "tags:    " << sqlite3_column_text(tag_stmt.get(), 0) << "\n";
    }
    return EXIT_SUCCESS;
}

int cmd_open(std::span<char *> args, SQLite3DB& db) {
    if (args.size() != 1) return EXIT_FAILURE;
    long id;
    if (!parse_id(args[0], id)) return EXIT_FAILURE;

    int rc;
    sqlite3_stmt *raw = nullptr;
    rc = sqlite3_prepare_v2(db.raw(), "SELECT url FROM entries WHERE id = ?", -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
    rc = sqlite3_bind_int(stmt.get(), 1, id);
    check_sqlite(rc, db.raw(), "bind");
    rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_DONE) {
        std::cerr << "no such entry: " << id << "\n";
        return EXIT_FAILURE;
    }
    if (rc != SQLITE_ROW) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }
    const char* url = (const char*)sqlite3_column_text(stmt.get(), 0);
    if (!url || !*url) {
        std::cerr << "entry " << id << " has no url\n";
        return EXIT_FAILURE;
    }

    // fork+exec, NOT system(): a url is db data and must never reach a shell
    pid_t pid = fork();
    if (pid == 0) {
        execlp("xdg-open", "xdg-open", url, (char*)nullptr);
        _exit(127); // only reached if exec failed
    }
    if (pid < 0) {
        std::cerr << "fork failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "opening " << url << "\n";
    return EXIT_SUCCESS;
}


int cmd_graph(std::span<char *> args, SQLite3DB& db){ 

    if (args.size() > 1) return EXIT_FAILURE;
    const char* path = args.empty() ? "graph.html" : args[0];
    //SELECTs entries and edges then parse it in my json graph
    const char *nodes_sql = "SELECT id, title FROM entries;";
    const char *links_sql = "SELECT a_id, b_id, weight FROM edges;";

    //create the json arrays
    nlohmann::json j;
    j["nodes"] = nlohmann::json::array();
    j["links"] = nlohmann::json::array();

    int rc;
    sqlite3_stmt *nodes_raw = nullptr;
    sqlite3_stmt *links_raw = nullptr;
    rc = sqlite3_prepare_v2(db.raw(), nodes_sql, -1, &nodes_raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt_nodes(nodes_raw);

    rc = sqlite3_prepare_v2(db.raw(), links_sql, -1, &links_raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt_links(links_raw);

    while((rc = sqlite3_step(stmt_nodes.get())) == SQLITE_ROW){
        int id = sqlite3_column_int(stmt_nodes.get(), 0);
        const char* title = (const char*)sqlite3_column_text(stmt_nodes.get(), 1);
        j["nodes"].push_back({{"id", id}, {"title", title ? title : ""}});
    }
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }


    while ((rc = sqlite3_step(stmt_links.get())) == SQLITE_ROW){
        int a_id = sqlite3_column_int(stmt_links.get(), 0);
        int b_id = sqlite3_column_int(stmt_links.get(), 1);
        double weight = sqlite3_column_double(stmt_links.get(), 2);
        j["links"].push_back({{"source", a_id}, {"target", b_id}, {"weight", weight} });
    }
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }

    
    std::string out = j.dump();
    size_t pos = 0;
    while ((pos = out.find('<', pos)) != std::string::npos) {
        out.replace(pos, 1, "\\u003c");
        pos += 6; //current indexed pos std::string::find returns an index
    }

    std::string html = kGraphTemplate;
    size_t pos_html = 0;

    // d3_min_js[] is not null-terminated, so build the string from pointer + length.
    // Inject trusted D3 FIRST, user-controlled graph data LAST: no replace pass ever
    // scans over attacker-controllable bytes (e.g. a title of "__GRAPH_DATA__").
    std::string d3(reinterpret_cast<const char*>(d3_min_js), d3_min_js_len);
    if ((pos_html = html.find("__D3_SOURCE__")) != std::string::npos) {
        html.replace(pos_html, strlen("__D3_SOURCE__"), d3);
    }

    if ((pos_html = html.find("__GRAPH_DATA__")) != std::string::npos) {
        html.replace(pos_html, strlen("__GRAPH_DATA__"), out);
    }

    std::ofstream file(path);
    if (!file) { return EXIT_FAILURE; }
    file << html;


    return EXIT_SUCCESS;
}

void step(std::vector<Entry>& nodes, 
          const std::vector<std::pair<int,int>>& edges,
          double k, double t, double W, double L) {
    const size_t n = nodes.size();
    std::vector<double> dx(n, 0.0),
                        dy(n, 0.0); //disp accumulators, zeroed

    // Repulsion, grid variant (F-R 1991 section 4): k^2/d falls off fast
    // enough that pairs further apart than 2k barely move each other, so
    // bucket nodes into 2k-sized cells and only look at the 3x3 cell
    // neighbourhood. All-pairs was O(n^2) = ~6s per layout at 2299 nodes;
    // this is ~O(n) while the layout stays near-uniform (the clamp box
    // guarantees it can't collapse into one cell for long).
    const double cell = 2.0 * k;
    const double cutoff2 = cell * cell;
    const int ncx = std::max(1, (int)(W / cell) + 1);
    const int ncy = std::max(1, (int)(L / cell) + 1);
    std::vector<std::vector<int>> grid(ncx * ncy);
    auto cell_x = [&](double x){ return std::clamp((int)(x / cell), 0, ncx - 1); };
    auto cell_y = [&](double y){ return std::clamp((int)(y / cell), 0, ncy - 1); };
    for (size_t v = 0; v < n; ++v)
        grid[cell_y(nodes[v].y) * ncx + cell_x(nodes[v].x)].push_back((int)v);

    // Tag clusters condense hundreds of nodes into one cell mid-relaxation,
    // where exact within-cell repulsion turns quadratic again. Stride-sample
    // big buckets instead: every `stride`-th member, force scaled by stride
    // so each sample stands in for its skipped neighbours. Deterministic,
    // and bounds the work per node no matter how clumped the graph gets.
    constexpr size_t kMaxCellSample = 32;
    for (size_t v = 0; v < n; ++v) {
        const int cx = cell_x(nodes[v].x), cy = cell_y(nodes[v].y);
        for (int gy = std::max(0, cy - 1); gy <= std::min(ncy - 1, cy + 1); ++gy) {
            for (int gx = std::max(0, cx - 1); gx <= std::min(ncx - 1, cx + 1); ++gx) {
                const auto& bucket = grid[gy * ncx + gx];
                const size_t stride = bucket.size() > kMaxCellSample
                                          ? bucket.size() / kMaxCellSample : 1;
                for (size_t bi = 0; bi < bucket.size(); bi += stride) {
                    int u = bucket[bi];
                    if ((size_t)u == v) continue;
                    double dx_ = nodes[v].x - nodes[u].x;
                    double dy_ = nodes[v].y - nodes[u].y;
                    double d2 = dx_*dx_ + dy_*dy_;
                    if (d2 == 0 || d2 > cutoff2) continue;
                    double d = std::sqrt(d2);
                    dx[v] += (dx_/d) * (k*k/d) * (double)stride; //direction * magnitude, x stride for the skipped members
                    dy[v] += (dy_/d) * (k*k/d) * (double)stride;
                }
            }
        }
    }

    for (auto& [a, b] : edges) {
        double dx_ = nodes[a].x - nodes[b].x;
        double dy_ = nodes[a].y - nodes[b].y;
        double d = std::sqrt(dx_*dx_ + dy_*dy_);
        if (d == 0) continue;

        double f = d*d/k;
        dx[a] -= (dx_/d) * f; dy[a] -= (dy_/d) * f;
        dx[b] += (dx_/d) * f; dy[b] += (dy_/d) * f;
    }

    // ---- apply: move each node, capped by temperature, then clamp to frame ----
    for (size_t v = 0; v < nodes.size(); ++v){
        double len = std::sqrt(dx[v]*dx[v] + dy[v]*dy[v]); // |disp|
        if (len == 0) continue;

        double step_len = std::min(len, t);

        nodes[v].x += (dx[v]/len) * step_len; 
        nodes[v].y += (dy[v]/len) * step_len;

        nodes[v].x = std::clamp(nodes[v].x, 0.0, W - 1); 
        nodes[v].y = std::clamp(nodes[v].y, 0.0, L - 1);
    }

}

int cmd_tui(std::span<char *> args, SQLite3DB& db){
    if (!args.empty()) return EXIT_FAILURE;

/* ---------------- ENTRIES -------------------- */
    std::vector<Entry> entries{};
    
    const char *nodes_sql = "SELECT id, title FROM entries;";
    int rc;
    sqlite3_stmt *nodes_raw = nullptr;
    //prepare
    rc = sqlite3_prepare_v2(db.raw(), nodes_sql, -1, &nodes_raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt_nodes(nodes_raw);

    //step
    while((rc = sqlite3_step(stmt_nodes.get())) == SQLITE_ROW){
        int id = sqlite3_column_int(stmt_nodes.get(), 0);
        const char* title = (const char*)sqlite3_column_text(stmt_nodes.get(), 1);
        Entry e {.id = id, .title = title};
        entries.push_back(e);
    }
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    } //finalize

/* ---------- layout space + phyllotaxis seeding ------------------- */
    // The physics space grows with the node count (~16 units^2 per node,
    // 2:1 aspect) so k = sqrt(W*L/n) stays ~4 at any scale. A fixed 80x40
    // field gave 2k nodes ~1 unit of spacing each and the layout piled up
    // into a blob; the canvas fit-transform absorbs whatever size this is.
    const double L = std::max(40.0, std::sqrt((double)std::max<size_t>(1, entries.size()) * 16.0 / 2.0));
    const double W = 2.0 * L;
    {
        // Sunflower/phyllotaxis disc: deterministic like a ring, but covers
        // the area uniformly, so a dense graph doesn't start life as one
        // overcrowded circle it has to untangle.
        constexpr double kGoldenAngle = 2.399963229728653;
        const double cx = W / 2.0, cy = L / 2.0;
        const double R  = std::min(W, L) / 2.0 * 0.9;   // disc radius, just inside the frame
        const double n  = std::max<double>(1.0, (double)entries.size());
        for (size_t i = 0; i < entries.size(); ++i) {
            double r     = R * std::sqrt(((double)i + 0.5) / n);
            double theta = (double)i * kGoldenAngle;
            entries[i].x = cx + r * std::cos(theta);
            entries[i].y = cy + r * std::sin(theta);
        }
    }

    //1. load every edge once, translated to entries[] indices
    std::unordered_map<int, int> id_to_idx; //db id -> position in entries
    for (int i = 0; i < (int)entries.size(); ++i)
        id_to_idx[entries[i].id] = i; 

/* ---------------load the edges as index pairs ------------------- */
    std::vector<std::pair<int, int>> edges;
    std::vector<std::vector<std::pair<int, double>>> adj(entries.size()); // idx -> (neighbour idx, weight)
    const char *edges_sql = "SELECT a_id, b_id, weight FROM edges;";

    sqlite3_stmt *edges_raw = nullptr;
    //prepare
    rc = sqlite3_prepare_v2(db.raw(), edges_sql, -1, &edges_raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt_edges(edges_raw);

    //step
    while((rc = sqlite3_step(stmt_edges.get())) == SQLITE_ROW){
        int a_id = sqlite3_column_int(stmt_edges.get(), 0);
        int b_id = sqlite3_column_int(stmt_edges.get(), 1);
        double w = sqlite3_column_double(stmt_edges.get(), 2);
        int a = id_to_idx[a_id], b = id_to_idx[b_id];
        edges.push_back({a, b});
        adj[a].push_back({b, w});
        adj[b].push_back({a, w});
    }
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    } //finalize

    // heaviest tie first, so the backlinks pane lists the closest entries on top
    for (auto& nb : adj)
        std::sort(nb.begin(), nb.end(),
                  [](const auto& p, const auto& q){ return p.second > q.second; });
    
    //2. relaxation parameters -- the schedule itself now runs one step per
    //FRAME inside the graph pane, so the TUI opens instantly and the graph
    //visibly untangles instead of blocking the first frame for ~1s
    double k = std::sqrt((W*L) / std::max<size_t>(1, entries.size()));
    double t = W / 10.0;     //initial temperature
    int iters_left = 50;

    /* -------------------- BACKLINKS -------------------------- */

    //screen
    auto screen = ScreenInteractive::Fullscreen();

    int selected = 0;      // entries[] index driving backlinks + graph highlight
    int menu_selected = 0; // row in the FILTERED entries menu
    int neighbour_selected = 0;
    std::unordered_set<int> neighbour_set; // entries[] indices of the selected node's neighbours
    double zoom = 1.0; // graph viewport: 1.0 = fit-all overview, +/- magnifies about the selected node

    std::vector<int> view;              // filtered menu row -> entries[] index
    std::vector<std::string> labels;    // titles for the filtered menu
    std::vector<std::string> neighbour_labels;
    std::string query;                  // live filter text

    // derive selected + backlinks from the filtered menu state
    auto refresh_selection = [&] {
        neighbour_labels.clear();
        neighbour_set.clear();
        if (view.empty()) { selected = -1; return; }
        menu_selected = std::clamp(menu_selected, 0, (int)view.size() - 1);
        selected = view[menu_selected];
        // the adjacency list was loaded once for the graph pane; reuse it
        // instead of re-running the edges-view self-join on every keystroke
        for (const auto& [idx, w] : adj[selected]) {
            neighbour_labels.push_back(entries[idx].title);
            neighbour_set.insert(idx);
        }
        neighbour_selected = 0;
    };

    // case-insensitive substring filter over titles; the graph keeps drawing
    // ALL nodes -- the filter is a navigation aid, not a subgraph
    auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c){ return std::tolower(c); });
        return s;
    };
    auto rebuild_view = [&] {
        view.clear();
        labels.clear();
        const std::string q = lower(query);
        for (int i = 0; i < (int)entries.size(); ++i) {
            if (q.empty() || lower(entries[i].title).find(q) != std::string::npos) {
                view.push_back(i);
                labels.push_back(entries[i].title);
            }
        }
        refresh_selection();
    };

    //Components (declared up front: the option callbacks cross-reference them)
    Component menu, menu2, filter_input;

    auto opt = MenuOption();
    opt.on_change = refresh_selection; //so when i up down the backlinks pane refreshes
    menu  = Menu(&labels, &menu_selected, opt);
    menu2 = Menu(&neighbour_labels, &neighbour_selected);

    InputOption in_opt;
    in_opt.placeholder = "type to filter";
    in_opt.multiline = false;
    in_opt.on_change = rebuild_view;
    in_opt.on_enter  = [&] { menu->TakeFocus(); }; // Enter drops you onto the results
    filter_input = Input(&query, in_opt);

    auto pane1 = Container::Vertical({filter_input, menu});

    auto menu_global = Container::Horizontal(
        {
            Renderer(pane1, [&] {
                bool focused = filter_input->Focused() || menu->Focused();
            return vbox({
                       window(text(" entries "),
                              text(std::to_string(view.size()) + "/" + std::to_string(entries.size()))),
                       hbox({text(" / "), filter_input->Render()}),
                       separator(),
                       (selected >= 0) ? text(entries[selected].title) : text("(no match)"),
                       menu->Render() | frame | size(HEIGHT, LESS_THAN, 10),
                   }) | borderStyled(focused ? Color::Green : Color::GrayDark) | flex;
            }),
            Renderer(menu2, [&] {
                bool focused = menu2 ->Focused();
            return vbox({
                       window(text("Backlinks = "), text(std::to_string(neighbour_selected))),
                       separator(),
                       (neighbour_selected >= 0 && neighbour_selected < (int)neighbour_labels.size())    // detail: bounds guard
                       ? text(neighbour_labels[neighbour_selected]) : text("(none)"),
                       menu2->Render() | frame | size(HEIGHT, LESS_THAN, 10),
                   }) | borderStyled(focused ? Color::Green : Color::GrayDark) | flex;
            })
        }
    );
    
    // keep canvas labels short so long titles don't run off the pane
    auto clip_label = [](const std::string& s) -> std::string {
        return s.size() > 16 ? s.substr(0, 15) + "~" : s;
    };

    auto graph_pane = Renderer([&] {
        // progressive relaxation: one step per frame, then request another
        // frame until the schedule is spent -- rendering IS the layout loop
        if (iters_left > 0) {
            step(entries, edges, k, t, W, L);
            t *= 0.95;
            --iters_left;
            screen.PostEvent(Event::Custom);
        }

        // canvas(w,h,fn) hands the lambda a FRESH canvas sized to the allocated
        // box at render time -> no smear, and it grows/shrinks with the terminal.
        // The (40,20) is only a minimum; flex lets it fill the pane.
        auto draw = [&](Canvas& c) {
            const int cw = c.width();
            const int ch = c.height();
            const int pad = 6;                     // px breathing room from the border

            // fit the static layout into the live canvas bounds (this is the zoom==1 view)
            double minx = 1e18, maxx = -1e18, miny = 1e18, maxy = -1e18;
            for (auto& e : entries) {
                minx = std::min(minx, e.x); maxx = std::max(maxx, e.x);
                miny = std::min(miny, e.y); maxy = std::max(maxy, e.y);
            }
            double spanx = std::max(maxx - minx, 1e-9);
            double spany = std::max(maxy - miny, 1e-9);
            auto fitX = [&](double x){ return pad + (x - minx) / spanx * (cw - 2 * pad); };
            auto fitY = [&](double y){ return pad + (y - miny) / spany * (ch - 2 * pad); };

            // Zoom = viewport transform: magnify by `zoom` ABOUT the selected node's
            // fit position, so the selected node stays put while its neighbourhood
            // spreads out (zoom==1 -> identity == fit-all). Moving the selection
            // (j/k) re-anchors the view -- that is how you "pan".
            bool have_sel = selected >= 0 && selected < (int)entries.size();
            double ax = have_sel ? fitX(entries[selected].x) : cw / 2.0;
            double ay = have_sel ? fitY(entries[selected].y) : ch / 2.0;
            auto MX = [&](double x){ return (int)(ax + (fitX(x) - ax) * zoom); };
            auto MY = [&](double y){ return (int)(ay + (fitY(y) - ay) * zoom); };

            // cheap viewport cull: at high zoom most nodes/edges fly far off the
            // canvas; skipping them keeps Bresenham from rasterising huge lines.
            auto on = [&](int px, int py){ return px >= -4 && px < cw + 4 && py >= -4 && py < ch + 4; };
            auto draw_edge = [&](int a, int b, const Color& col){
                int x1 = MX(entries[a].x), y1 = MY(entries[a].y);
                int x2 = MX(entries[b].x), y2 = MY(entries[b].y);
                if ((x1 < 0 && x2 < 0) || (x1 >= cw && x2 >= cw) ||
                    (y1 < 0 && y2 < 0) || (y1 >= ch && y2 >= ch)) return;   // both off the same side
                c.DrawPointLine(x1, y1, x2, y2, col);
            };

            // Draw back-to-front (z-order): a node/edge sharing a braille cell
            // overwrites the cell's colour, so highlights MUST come last.
            for (auto& [a, b] : edges)
                if (a != selected && b != selected) draw_edge(a, b, Color::GrayDark);
            for (auto& [a, b] : edges)
                if (a == selected || b == selected) draw_edge(a, b, Color::Yellow);

            for (int i = 0; i < (int)entries.size(); ++i) {
                if (i == selected || neighbour_set.count(i)) continue;
                int px = MX(entries[i].x), py = MY(entries[i].y);
                if (on(px, py)) c.DrawPoint(px, py, true, Color::GrayDark);
            }
            for (int i : neighbour_set) {
                if (i == selected) continue;
                int px = MX(entries[i].x), py = MY(entries[i].y);
                if (!on(px, py)) continue;
                c.DrawPoint(px, py, true, Color::GreenLight);
                c.DrawText(px + 6, py, clip_label(entries[i].title), Color::Green);
            }
            if (have_sel) {
                int px = MX(entries[selected].x), py = MY(entries[selected].y);
                c.DrawPointCircleFilled(px, py, 2, Color::Yellow);
                c.DrawText(px + 6, py, clip_label(entries[selected].title), Color::Yellow);
            }
        };

        // zoom readout to one decimal (avoids pulling in <cstdio>)
        int z10 = (int)(zoom * 10 + 0.5);
        std::string zlabel = std::to_string(z10 / 10) + "." + std::to_string(z10 % 10);
        return window(text(" graph  [ +/- zoom  0 reset ]  " + zlabel + "x "),
                      canvas(40, 20, draw)) | flex;
    });

    auto root = Container::Vertical({
        menu_global, 
        graph_pane
    });

      auto ui = CatchEvent(root, [&](Event e){
            if (e == Event::Escape) {   // clear the filter from anywhere
                query.clear();
                rebuild_view();
                return true;
            }
            if (filter_input->Focused()) return false; // typing belongs to the filter box
            if (e == Event::Character('/')) {          // vim-style: jump to the filter
                filter_input->TakeFocus();
                return true;
            }
            if (e == Event::Character('q')) {
                screen.Exit();
                return true;
            }
            // zoom keys (consume so they don't reach the menu); j/k stay with the menu
            if (e == Event::Character('+') || e == Event::Character('=')) {
                zoom = std::min(zoom * 1.3, 60.0);
                return true;
            }
            if (e == Event::Character('-') || e == Event::Character('_')) {
                zoom = std::max(zoom / 1.3, 1.0);   // 1.0 floor = fit-all overview
                return true;
            }
            if (e == Event::Character('0')) {
                zoom = 1.0;
                return true;
            }
            return false;
        });

      rebuild_view();
      pane1->SetActiveChild(menu); // open on the list: q quits, / reaches the filter
      screen.Loop(ui);

    return EXIT_SUCCESS;
}
int cmd_stats(std::span<char *> args, SQLite3DB& db) {
    if (!args.empty()) return EXIT_FAILURE;

    int rc;
    sqlite3_stmt *raw = nullptr;
    const char *sql =
        "SELECT (SELECT COUNT(*) FROM entries), "
        "       (SELECT COUNT(*) FROM entries WHERE is_auto = 1), "
        "       (SELECT COUNT(*) FROM tags), "
        "       (SELECT COUNT(*) FROM entry_tags), "
        "       (SELECT COUNT(*) FROM edges)";
    rc = sqlite3_prepare_v2(db.raw(), sql, -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);

    rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_ROW) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }
    std::cout << "entries:    " << sqlite3_column_int(stmt.get(), 0)
              << " (" << sqlite3_column_int(stmt.get(), 1) << " auto-imported)\n"
              << "tags:       " << sqlite3_column_int(stmt.get(), 2) << "\n"
              << "entry-tags: " << sqlite3_column_int(stmt.get(), 3) << "\n"
              << "edges:      " << sqlite3_column_int(stmt.get(), 4) << "\n";

    sqlite3_stmt *dom_raw = nullptr;
    const char *dom_sql =
        "SELECT domain, COUNT(*) AS c FROM entries "
        "WHERE domain IS NOT NULL AND domain != '' "
        "GROUP BY domain ORDER BY c DESC LIMIT 5";
    rc = sqlite3_prepare_v2(db.raw(), dom_sql, -1, &dom_raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr dom_stmt(dom_raw);

    bool first = true;
    while ((rc = sqlite3_step(dom_stmt.get())) == SQLITE_ROW) {
        if (first) { std::cout << "top domains:\n"; first = false; }
        const char* domain = (const char*)sqlite3_column_text(dom_stmt.get(), 0);
        std::cout << "  " << (domain ? domain : "") << " ("
                  << sqlite3_column_int(dom_stmt.get(), 1) << ")\n";
    }
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db.raw()) + "\n");
    }
    return EXIT_SUCCESS;
}

