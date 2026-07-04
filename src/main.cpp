#include <sqlite3.h>
#include <iostream>
#include "core/database.h"
#include "cli/args.h"
#include "core/schema.h"

#ifndef GRAPHDATA_VERSION
#define GRAPHDATA_VERSION "dev"
#endif

int main(int argc, char **argv) {
    try {

        ParsedArgs args = parse_args(argc, argv);
        if (args.subcommand == "help") {
            print_usage(std::cout);
            return EXIT_SUCCESS;
        }
        if (args.subcommand == "version") {
            std::cout << "graphdata " << GRAPHDATA_VERSION << "\n";
            return EXIT_SUCCESS;
        }
        if (args.db_path.empty()) {
            args.db_path = default_db_path(); //only touch the filesystem once we know we run a real command
        }
        SQLite3DB db(args.db_path); //init database
        init_schema(db); //init sql schema
        return dispatch(args.subcommand, args.handler_args, db); //execute the subcommand and return its error code

    } catch (std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return EXIT_FAILURE;
    }

}
