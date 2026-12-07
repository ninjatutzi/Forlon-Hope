cmake_minimum_required(VERSION 3.20)
project(ForlonHope VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# --- raylib: window, input, rendering, shaders -----------------------------
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
FetchContent_Declare(raylib
  GIT_REPOSITORY https://github.com/raysan5/raylib.git
  GIT_TAG 5.5
  GIT_SHALLOW TRUE)

# --- Dear ImGui: the whole game UI -----------------------------------------
FetchContent_Declare(imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.92.7
  GIT_SHALLOW TRUE)

# --- rlImGui: raylib backend for ImGui -------------------------------------
FetchContent_Declare(rlimgui
  GIT_REPOSITORY https://github.com/raylib-extras/rlImGui.git
  GIT_TAG 118221c8a532501a3c2c236b62950877cbefc2b4)  # tag Raylib_5_5 (needs ImGui >= 1.92)

# --- nlohmann/json: data files ---------------------------------------------
FetchContent_Declare(json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.11.3
  GIT_SHALLOW TRUE)
set(JSON_BuildTests OFF CACHE INTERNAL "")

FetchContent_MakeAvailable(raylib json)
FetchContent_GetProperties(imgui)
if(NOT imgui_POPULATED)
  FetchContent_Populate(imgui)
endif()
FetchContent_GetProperties(rlimgui)
if(NOT rlimgui_POPULATED)
  FetchContent_Populate(rlimgui)
endif()

add_library(imgui_rl STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/imgui_demo.cpp
  ${rlimgui_SOURCE_DIR}/rlImGui.cpp)
target_include_directories(imgui_rl PUBLIC ${imgui_SOURCE_DIR} ${rlimgui_SOURCE_DIR})
target_compile_definitions(imgui_rl PUBLIC NO_FONT_AWESOME IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
target_link_libraries(imgui_rl PUBLIC raylib)

# --- the game ----------------------------------------------------------------
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
add_executable(forlon_hope ${GAME_SOURCES})
target_include_directories(forlon_hope PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(forlon_hope PRIVATE raylib imgui_rl nlohmann_json::nlohmann_json)
target_compile_definitions(forlon_hope PRIVATE FH_DATA_DIR="${CMAKE_SOURCE_DIR}")
if(MSVC)
  target_compile_options(forlon_hope PRIVATE /W3 /utf-8)
else()
  target_compile_options(forlon_hope PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
endif()
if(APPLE)
  target_link_libraries(forlon_hope PRIVATE "-framework IOKit" "-framework Cocoa" "-framework OpenGL")
endif()
if(MINGW)
  target_link_options(forlon_hope PRIVATE -static -static-libgcc -static-libstdc++ -mwindows)
endif()

# --- launcher: compiles the game if needed, then starts it -------------------
add_executable(ForlonHope ${CMAKE_SOURCE_DIR}/tools/launcher/launcher.cpp)
set_target_properties(ForlonHope PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR})
if(MINGW)
  target_link_options(ForlonHope PRIVATE -static -static-libgcc -static-libstdc++)
endif()
