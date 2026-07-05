#pragma once
#include <span>
#include "../core/database.h"


int cmd_add(std::span<char *> args, SQLite3DB& db);
int cmd_list(std::span<char *> args, SQLite3DB& db);
int cmd_search(std::span<char *> args, SQLite3DB& db);
int cmd_graph(std::span<char *> args, SQLite3DB& db);
int cmd_import_firefox(std::span<char *> args, SQLite3DB& db);
int cmd_autotag(std::span<char *> args, SQLite3DB& db);
int cmd_tag(std::span<char *> args, SQLite3DB& db);
int cmd_untag(std::span<char *> args, SQLite3DB& db);
int cmd_remove(std::span<char *> args, SQLite3DB& db);
int cmd_note(std::span<char *> args, SQLite3DB& db);
int cmd_show(std::span<char *> args, SQLite3DB& db);
int cmd_open(std::span<char *> args, SQLite3DB& db);
int cmd_edge(std::span<char *> args, SQLite3DB& db);
int cmd_neighbours(std::span<char *> args, SQLite3DB& db);
int cmd_stats(std::span<char *> args, SQLite3DB& db);
int cmd_tui(std::span<char *> args, SQLite3DB& db);
