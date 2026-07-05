# GraphData

A personal knowledge graph in your terminal. GraphData turns your browsing
history and hand-curated links into a searchable, tagged, force-directed
graph — stored in a single SQLite file, rendered either as an interactive
TUI dashboard or as a self-contained HTML page.

```
graphdata import-firefox   # pull your Firefox history (finds the profile itself)
graphdata autotag          # derive keyword + domain tags -> graph edges
graphdata tui              # browse it: entries, backlinks, live force graph
```

No server, no cloud, no Electron. One binary, one database file.

## What it does

- **Import** Firefox history straight from the live profile. GraphData
  locates the newest `places.sqlite` (classic `~/.mozilla` and XDG layouts),
  snapshots it safely while Firefox is running, and imports every entry
  with `frecency > 100`. Re-imports are idempotent: only new history is added.
- **Tag** entries by hand (`graphdata tag 42 rust`) or automatically:
  `autotag` derives tags from title keywords (via the same FTS5 tokenizer
  that powers search) and from shared domains.
- **Connect**: entries that share tags become weighted edges (Jaccard
  similarity over tag sets), computed by a SQL view — the graph is always
  in sync with the data.
- **Search** titles and notes with SQLite FTS5 (`graphdata search 'rust*'`).
- **Visualise**:
  - `graphdata tui` — an FTXUI dashboard with a filterable entry list
    (`/` to search-as-you-type), a backlinks pane, and a braille-rendered
    force-directed graph wired to the selection (highlighted node +
    neighbours, zoom with `+`/`-`/`0`) that untangles live on screen.
  - `graphdata graph` — exports a self-contained dark-theme HTML file
    (D3 is embedded, works offline) with pan, zoom, drag, and hover
    spotlight on a `<canvas>` renderer that stays smooth past 2k nodes.

## Build from source

Dependencies: CMake >= 3.15, a C++20 compiler, SQLite3 dev headers, `xxd`
(usually shipped with vim). FTXUI and nlohmann/json are fetched
automatically at configure time.

```
cmake -S . -B build
cmake --build build
build/graphdata --version
```

Install (optional): `cmake --install build --prefix ~/.local` puts
`graphdata` on your PATH.

Arch: `pacman -S cmake sqlite vim`. Debian/Ubuntu:
`apt install cmake libsqlite3-dev sqlite3 xxd build-essential`.

## Usage

The database defaults to `$XDG_DATA_HOME/graphdata/graphdata.db`
(`~/.local/share/graphdata/graphdata.db`), created on first use; pass
`--db PATH` to use another file.

```
usage: graphdata [--db PATH] <command> [args...]

  add <title> <url>        add an entry by hand
  list                     print every entry (id | title | url)
  show <id>                full detail for one entry (tags, notes, dates)
  open <id>                open the entry's url in your browser
  remove <id>              delete an entry (tags and search index follow)
  note <id> <text...>      attach a note; notes are full-text searchable
  search <query>           full-text search over titles/notes (FTS5 syntax)
  tag <id> <name>          tag an entry (creates the tag if new)
  untag <id> <name>        remove a tag from an entry
  import-firefox [places]  import browsing history; no arg = newest profile
  autotag                  derive keyword + domain tags -> graph edges
  edge                     print all edges (shared-tag Jaccard weights)
  neighbour <id>           print an entry's neighbours, heaviest first
  stats                    entry/tag/edge counts and top domains
  graph [out.html]         export an interactive graph (default graph.html)
  tui                      dashboard: entries, backlinks, force graph
```

In the TUI: arrows/`j`/`k` move, Tab/arrows switch panes, `/` jumps to
the filter box (Enter drops onto the results, Escape clears), `+`/`-`/`0`
zoom the graph about the selected node, `q` quits.

Everything prints pipe-friendly `a | b | c` lines, so the usual
`graphdata list | grep …` compositions work.

## How it works

- **Storage** is plain SQLite: `entries`, `tags`, and an `entry_tags`
  bridge table. An `edges` view self-joins the bridge to produce weighted
  edges (`|A ∩ B| / |A ∪ B|` over tag sets) — no edge state to maintain.
- **Search** is an FTS5 external-content table kept in sync by triggers.
- **Autotag** reuses the FTS5 vocabulary (`fts5vocab`) for keyword tags
  (document frequency 2–25, length >= 4, stopword-filtered) and the
  `domain` column for site tags. Every tag family is capped per tag so a
  frequently-visited site cannot degenerate into a giant clique.
- **Layout** is a hand-rolled Fruchterman–Reingold with the grid
  optimisation from the 1991 paper: repulsion only considers the 3x3
  neighbourhood of 2k-sized cells, and the physics space scales with
  sqrt(n), so a 2300-node graph lays out in well under a second.
- **TUI rendering** uses FTXUI's braille canvas, sized to the pane at
  render time; the HTML export embeds D3 v7 and draws to `<canvas>`.

## Development

```
./test.sh
```

builds and runs the end-to-end suite (assertion helpers over the real
binary against throwaway databases, including import fixtures and an
XSS-escape test for the HTML export).

## License

MIT — see [LICENSE](LICENSE).
