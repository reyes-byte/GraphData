#pragma once

#include <memory>
#include <sqlite3.h>
#include <stdexcept>
#include <string>
#include <string_view>

//include guard in case [ep[;e include this header twice
struct Sqlite3StmtDeleter {
    void operator()(sqlite3_stmt* stmt) const noexcept {
        if (stmt) sqlite3_finalize(stmt);      
    }
};

using StmtPtr = std::unique_ptr<sqlite3_stmt, Sqlite3StmtDeleter>;

struct Sqlite3Deleter {
    void operator()(sqlite3 *db) const noexcept {
        if (db) sqlite3_close_v2(db);
    }
};


class SQLite3DB {
    public:  
        explicit SQLite3DB(std::string_view path ,
                           int flag = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE ) {
            std::string p(path);
            sqlite3 *raw = nullptr;
            int rc = sqlite3_open_v2(p.c_str(), &raw, flag, nullptr);
            handle_.reset(raw);
            if (rc != SQLITE_OK) {
                throw std::runtime_error(raw != nullptr ? sqlite3_errmsg(raw)
                                                : "Failed to open database");
            }

            if (!(flag & SQLITE_OPEN_READONLY)) {
                sqlite3_exec(raw, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);
            }
        }
        sqlite3 *raw() const noexcept { return handle_.get(); }
        
    private:
        std::unique_ptr<sqlite3, Sqlite3Deleter> handle_;
      
};
