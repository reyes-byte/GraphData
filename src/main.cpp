#include <sqlite3.h>
#include <iostream> 
#include "core/database.h"
#include "cli/args.h"
#include "core/schema.h"


int main(int argc, char **argv) {
    try {

        ParsedArgs args = parse_args(argc, argv);    
        SQLite3DB db(args.db_path); //init database
        init_schema(db); //init sql schema
        return dispatch(args.subcommand, args.handler_args, db); //execute the subcommand and return its error code
    
    } catch (std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return EXIT_FAILURE;
    }

}
