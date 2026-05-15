#pragma once
#include <span>
#include "../core/database.h"
#include <string_view>

/*cleaner approach for throwig*/
struct ParsedArgs {
    std::string_view db_path;
    std::string_view subcommand;
    std::span<char*> handler_args;
};

ParsedArgs parse_args(int argc, char **argv);


int dispatch(std::string_view subcommand, std::span<char*> handler_args, SQLite3DB& db);


