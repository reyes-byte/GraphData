#include <unordered_map>
#include <unordered_set>
#include <string>
#include <functional>
#include <iostream>
#include <string.h>
#include <cstdlib>
#include "../core/database.h"
#include "args.h"
#include "commands.h"


//responsible for throwing
ParsedArgs parse_args(int argc, char **argv) {
    ParsedArgs results; //struct we are using
    std::span<char*> args(argv, argc); //points at [0] 
    args = args.subspan(1); //strip executable
    static const std::unordered_set<std::string> kValueFlags = { "--db", "--since"}; //to find Flags like --db

    /*looop*/
    int i = 0; //index
    while(i < args.size()) { 
        if (strncmp("--", args[i], 2) == 0) { //comparing 2 bytes of span eg. --tags --db
            if(kValueFlags.contains(args[i])) { //if it contains --db 
                if (i + 1 >= args.size()) throw std::runtime_error("missing value for --db"); // if user only gave --db then throw the results
                results.db_path = args[i + 1]; //parse the database path into db_path
                i += 2; // go to the token mentioned in d_map 
            } else {
                ++i; // go to the next token 
            }
            continue; //loop till it ends
        }
        results.subcommand = args.subspan(i)[0]; // add list are called subcommands after i+=2 
        results.handler_args = args.subspan(i + 1); //these are like title urls notes etc etc.
        break;
    }
    if (results.subcommand.empty()) { //add list 
        throw std::runtime_error("no subcommand provided\nusage: app [--db PATH] <subcommand> [args...]\n");
    }   
    if (results.db_path.empty()) {// these are like the URLs
        throw std::runtime_error("--db PATH is required");
    }
    return results; //return full datastruct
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
        {"edge", cmd_edge},
        {"neighbour", cmd_neighbours},
        {"graph", cmd_graph},
        {"tui", cmd_tui}
    };
       
    auto it = d_map.find(std::string(subcommand)); //find subcommand on the map
    if (it == d_map.end()) {  
        std::cerr << "unknown subcommand: " << subcommand << "\n";
        return EXIT_FAILURE;
    }
    
//call the function which takes handler_args and the database in concern
    return it->second(handler_args, db);
    
    
}
