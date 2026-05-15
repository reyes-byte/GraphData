


cmake_minimum_required(VERSION 3.15)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

project(GraphData VERSION 0.0.1 LANGUAGES CXX)
#create an executable target named app
add_executable(app
    src/main.cpp
    src/cli/args.cpp
    src/cli/commands.cpp
    src/core/schema.cpp
)

#locates in disk 
find_package(SQLite3 REQUIRED)
target_link_libraries(app PRIVATE SQLite3::SQLite3)

include(FetchContent)
FetchContent_Declare(ftxui
  GIT_REPOSITORY https://github.com/ArthurSonzogni/ftxui
  GIT_TAG v6.1.9
)
FetchContent_MakeAvailable(ftxui)

target_link_libraries(app PRIVATE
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


target_link_libraries(app PRIVATE nlohmann_json::nlohmann_json)

FetchContent_Declare(
  toml11
  GIT_REPOSITORY https://github.com/ToruNiina/toml11.git
  GIT_TAG        v4.4.0
)
FetchContent_MakeAvailable(toml11)
target_link_libraries(app PRIVATE toml11::toml11)


FetchContent_Declare(
  md4c
  GIT_REPOSITORY https://github.com/mity/md4c
  GIT_TAG        release-0.5.2
)
FetchContent_MakeAvailable(md4c)

target_link_libraries(app PRIVATE md4c)

