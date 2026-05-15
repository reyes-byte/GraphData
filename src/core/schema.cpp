#include <stdexcept>
#include "database.h"
#include "schema.h"



void init_schema(SQLite3DB& db) {
    char *errmsg = nullptr;
    int rv = sqlite3_exec(
            db.raw(),
            kSchemaSQL,
            nullptr, //no callback, just fire and forget
            nullptr, 
            &errmsg
        );

    if (rv != SQLITE_OK) {
        std::string msg = errmsg ? errmsg : "schema init failed";
        sqlite3_free(errmsg);
        throw std::runtime_error(msg);
    }

    sqlite3_free(errmsg);
}
