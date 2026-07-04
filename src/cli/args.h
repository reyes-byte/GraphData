#pragma once
#include <span>
#include <string>
#include <string_view>
#include <ostream>
#include "../core/database.h"

/*cleaner approach for throwig*/
struct ParsedArgs {
    std::string db_path;      // owned: may come from argv or the XDG default
    std::string_view subcommand;
    std::span<char*> handler_args;
};

ParsedArgs parse_args(int argc, char **argv);

// $XDG_DATA_HOME/graphdata/graphdata.db (or ~/.local/share/...), parent dirs created
std::string default_db_path();

void print_usage(std::ostream& out);

int dispatch(std::string_view subcommand, std::span<char*> handler_args, SQLite3DB& db);
