#include "commands.h"
#include <stdexcept>
#include <iostream>
///

constexpr int EXPECTED_PLACES_SCHEMA_VERSION = 85;

inline void check_sqlite(int rc, sqlite3* db, const char *op) {
    if (rc != SQLITE_OK) {
        throw std::runtime_error(std::string(op) + ": " + sqlite3_errmsg(db) + "\n");
    }
}


int cmd_add(std::span<char *> args, SQLite3DB& db) { 
    
    if (args.size() < 2) {
        return EXIT_FAILURE;
    }
    int rc;
    sqlite3_stmt *raw = nullptr;
    const char *sql = "INSERT INTO entries (title, url) VALUES (?, ?)";

    //prepare sql statement
    rc = sqlite3_prepare_v2(db.raw(), sql, -1, &raw, NULL);
    check_sqlite(rc, db.raw(), "prepare");
    StmtPtr stmt(raw);
    //--------------BIND------------------------------
    rc = sqlite3_bind_text(stmt.get(), 1, args[0] ,-1, SQLITE_STATIC); //title
    check_sqlite(rc, db.raw(), "bind");
    
    rc = sqlite3_bind_text(stmt.get(), 2, args[1] ,-1, SQLITE_STATIC); //url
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

int cmd_import_firefox(std::span<char *> args, SQLite3DB &db){ 
    if (args.size() != 1) {
        return EXIT_FAILURE;
    }
    
    //database connection(Open SNAPSHOT with SQLITE_OPEN_READONLY)
    int rc;
    SQLite3DB uv_db(args[0], SQLITE_OPEN_READONLY); 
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
 
    //compare schema versions
    if (user_version != EXPECTED_PLACES_SCHEMA_VERSION) {
        throw std::runtime_error("Firefox places schema version mismatch seen " +
                                std::to_string(user_version) + ", expected: " + 
                                std::to_string(EXPECTED_PLACES_SCHEMA_VERSION));
    }
}//stmt is finalised here

//PREPARE SELECT on the snapshot; Prepare INSERT on yours
    sqlite3_stmt *select_raw = nullptr;
    const char* select_sql =  "SELECT title, url, last_visit_date FROM moz_places "
                              "WHERE url is NOT NULL AND frecency > 100 ORDER BY frecency DESC";
    rc = sqlite3_prepare_v2(uv_db.raw(), select_sql, -1, &select_raw, NULL);
    check_sqlite(rc, uv_db.raw(), "prepare");
    StmtPtr select_stmt(select_raw);

    //INSERT
    sqlite3_stmt *insert_raw = nullptr;
    const char* insert_sql = "INSERT INTO entries (title, url, created_at) "
                             "VALUES (?, ?, datetime(?/1000000, 'unixepoch', 'localtime'))";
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
    int number_of_rows = 0;
        while ((rc = sqlite3_step(select_stmt.get())) == SQLITE_ROW) {
            const char * title = (const char*)sqlite3_column_text(select_stmt.get(), 0);
            const char* url = (const char*)sqlite3_column_text(select_stmt.get(), 1);
            int64_t last_visit_date = sqlite3_column_int64(select_stmt.get(), 2);

            //bind text to main database
            rc = sqlite3_bind_text(insert_stmt.get(), 1, (title ? title: ""), -1, SQLITE_TRANSIENT);
            check_sqlite(rc, db.raw(), "bind");
            rc = sqlite3_bind_text(insert_stmt.get(), 2, url, -1, SQLITE_TRANSIENT);
            check_sqlite(rc, db.raw(), "bind");
            rc = sqlite3_bind_int64(insert_stmt.get(), 3, last_visit_date);
            check_sqlite(rc, db.raw(), "bind");

            //step if successful
            rc = sqlite3_step(insert_stmt.get()); //executes
            if (rc != SQLITE_DONE) {
                throw std::runtime_error(std::string("step ") + sqlite3_errmsg(db.raw()));
            }
            ++number_of_rows;
            rc = sqlite3_reset(insert_stmt.get());//rewinds VM so we can step again
        }
        if (rc != SQLITE_DONE) {
            throw std::runtime_error(std::string("step ") + sqlite3_errmsg(db.raw()));
        }

        rc = sqlite3_exec(db.raw(), "COMMIT", nullptr, nullptr, nullptr);
        check_sqlite(rc, db.raw(), "exec");
        //prints number of rows
        std::cout << number_of_rows << " rows inserted into database" << '\n';

    } catch(std::exception& e) {
        sqlite3_exec(db.raw(), "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
 
    //finalize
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
    const char *sql = "SELECT a_id, b_id, a_count, b_count, intersection, CAST(intersection AS REAL) / (a_count + b_count - intersection) AS weight FROM edges ORDER BY weight DESC";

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

int cmd_graph(std::span<char *> args, SQLite3DB& db){ return 0; }
int cmd_stats(std::span<char *> args, SQLite3DB& db) { return 0; }

