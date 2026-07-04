cmake_minimum_required(VERSION 3.15)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # emit compile_commands.json so clangd/Neovim sees per-file flags

project(GraphData VERSION 0.1.0 LANGUAGES CXX)

add_executable(graphdata
    src/main.cpp
    src/cli/args.cpp
    src/cli/commands.cpp
    src/core/schema.cpp
)
# single source of truth for the version string printed by --version
target_compile_definitions(graphdata PRIVATE GRAPHDATA_VERSION="${PROJECT_VERSION}")

# Bake minified D3 into the binary so generated graph.html is offline/self-contained.
# xxd -i turns the .js into a C array (d3_min_js[] + d3_min_js_len); -n names the symbol.
set(D3_EMBED_HEADER ${CMAKE_CURRENT_BINARY_DIR}/d3_embed.h)
add_custom_command(
    OUTPUT ${D3_EMBED_HEADER}
    COMMAND xxd -i -n d3_min_js
            ${CMAKE_CURRENT_SOURCE_DIR}/third_party/d3.v7.min.js
            ${D3_EMBED_HEADER}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/d3.v7.min.js
    COMMENT "Embedding D3 -> d3_embed.h"
    VERBATIM
)
# Listing the generated header in the target's sources forces the rule to run
# (add_custom_command OUTPUT is lazy); build dir on the include path so the #include resolves.
target_sources(graphdata PRIVATE ${D3_EMBED_HEADER})
target_include_directories(graphdata PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

#locates in disk
find_package(SQLite3 REQUIRED)
target_link_libraries(graphdata PRIVATE SQLite3::SQLite3)

include(FetchContent)
FetchContent_Declare(ftxui
  GIT_REPOSITORY https://github.com/ArthurSonzogni/ftxui
  GIT_TAG v6.1.9
)
FetchContent_MakeAvailable(ftxui)

target_link_libraries(graphdata PRIVATE
    # Chose a submodule
    ftxui::component
    ftxui::dom
    ftxui::screen
)

# CMakeLists.txt
find_package(nlohmann_json 3.12.0 QUIET)
if (NOT nlohmann_json_FOUND)
   include(FetchContent)
   FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz)
   FetchContent_MakeAvailable(json)
endif()


target_link_libraries(graphdata PRIVATE nlohmann_json::nlohmann_json)

FetchContent_Declare(
  toml11
  GIT_REPOSITORY https://github.com/ToruNiina/toml11.git
  GIT_TAG        v4.4.0
)
FetchContent_MakeAvailable(toml11)
target_link_libraries(graphdata PRIVATE toml11::toml11)


FetchContent_Declare(
  md4c
  GIT_REPOSITORY https://github.com/mity/md4c
  GIT_TAG        release-0.5.2
)
FetchContent_MakeAvailable(md4c)

target_link_libraries(graphdata PRIVATE md4c)

