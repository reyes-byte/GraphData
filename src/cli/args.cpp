#include <unordered_map>
#include <string>
#include <functional>
#include <iostream>
#include <cstdlib>
#include <filesystem>
#include "../core/database.h"
#include "args.h"
#include "commands.h"

static const char* kUsageHint =
    "usage: graphdata [--db PATH] <command> [args...]\n"
    "run 'graphdata help' for the full command list\n";

void print_usage(std::ostream& out) {
    out <<
        "GraphData -- a personal knowledge graph in your terminal\n"
        "\n"
        "usage: graphdata [--db PATH] <command> [args...]\n"
        "\n"
        "  --db PATH    database file (default: $XDG_DATA_HOME/graphdata/graphdata.db)\n"
        "  --help, -h   show this help\n"
        "  --version    print version\n"
        "\n"
        "commands:\n"
        "  add <title> <url>        add an entry by hand\n"
        "  list                     print every entry (id | title | url)\n"
        "  show <id>                full detail for one entry (tags, notes, dates)\n"
        "  open <id>                open the entry's url in your browser\n"
        "  remove <id>              delete an entry (tags and search index follow)\n"
        "  note <id> <text...>      attach a note; notes are full-text searchable\n"
        "  search <query>           full-text search over titles/notes (FTS5 syntax)\n"
        "  tag <id> <name>          tag an entry (creates the tag if new)\n"
        "  untag <id> <name>        remove a tag from an entry\n"
        "  import-firefox [places]  import browsing history; no arg = newest profile\n"
        "  autotag                  derive keyword + domain tags -> graph edges\n"
        "  edge                     print all edges (shared-tag Jaccard weights)\n"
        "  neighbour <id>           print an entry's neighbours, heaviest first\n"
        "  stats                    entry/tag/edge counts and top domains\n"
        "  graph [out.html]         export an interactive graph (default graph.html)\n"
        "  tui                      dashboard: entries, backlinks, force graph\n";
}

//responsible for throwing
ParsedArgs parse_args(int argc, char **argv) {
    ParsedArgs results; //struct we are using
    std::span<char*> args(argv, argc); //points at [0]
    args = args.subspan(1); //strip executable

    size_t i = 0;
    while (i < args.size()) {
        std::string_view tok = args[i];
        // help/version need no db and no dispatch; resolve them here
        if (tok == "--help" || tok == "-h" || tok == "help") {
            results.subcommand = "help";
            return results;
        }
        if (tok == "--version") {
            results.subcommand = "version";
            return results;
        }
        if (tok == "--db") {
            if (i + 1 >= args.size())
                throw std::runtime_error(std::string("missing value for --db\n") + kUsageHint);
            results.db_path = args[i + 1];
            i += 2;
            continue;
        }
        if (tok.starts_with("--")) { //silently skipping a typo'd flag would just confuse
            throw std::runtime_error("unknown flag: " + std::string(tok) + "\n" + kUsageHint);
        }
        results.subcommand = tok;
        results.handler_args = args.subspan(i + 1); //these are like title urls notes etc etc.
        break;
    }
    if (results.subcommand.empty()) { //add list
        throw std::runtime_error(std::string("no subcommand provided\n") + kUsageHint);
    }
    return results; //db_path may be empty: main fills in the default AFTER
                    //help/version, so `graphdata help` never creates a db
}

std::string default_db_path() {
    namespace fs = std::filesystem;
    fs::path base;
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg) {
        base = xdg;
    } else if (const char* home = std::getenv("HOME")) {
        base = fs::path(home) / ".local/share";
    } else {
        throw std::runtime_error("cannot resolve a default database path (no HOME set); pass --db PATH");
    }
    fs::path dir = base / "graphdata";
    fs::create_directories(dir);
    return (dir / "graphdata.db").string();
}

//mainly used to call the function
int dispatch(std::string_view subcommand, std::span<char*> handler_args, SQLite3DB& db) {
    //dispatch table
    static std::unordered_map<std::string, std::function<int(std::span<char *>, SQLite3DB&)>> d_map = {
        {"add", cmd_add},
        {"list", cmd_list},
        {"search", cmd_search},
        {"import-firefox", cmd_import_firefox},
        {"autotag", cmd_autotag},
        {"tag", cmd_tag},
        {"untag", cmd_untag},
        {"remove", cmd_remove},
        {"note", cmd_note},
        {"show", cmd_show},
        {"open", cmd_open},
        {"edge", cmd_edge},
        {"neighbour", cmd_neighbours},
        {"stats", cmd_stats},
        {"graph", cmd_graph},
        {"tui", cmd_tui}
    };

    auto it = d_map.find(std::string(subcommand)); //find subcommand on the map
    if (it == d_map.end()) {
        std::cerr << "unknown subcommand: " << subcommand << "\n" << kUsageHint;
        return EXIT_FAILURE;
    }

//call the function which takes handler_args and the database in concern
    return it->second(handler_args, db);
}
