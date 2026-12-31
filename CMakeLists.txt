cmake_minimum_required(VERSION 3.20)

if(CMAKE_GENERATOR MATCHES "Ninja")
  # Ninja prints "Re-running CMake..." without a line break. End that line here,
  # so that the first message of CMake does not continue it.
  message("")
endif()

project(yagitui VERSION 0.1.0 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "yagitui only supports Windows")
endif()

option(YAGITUI_BUILD_TESTS "Build the regression tests (needs Python 3)" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# --- FTXUI: use an installed package, otherwise download it ---

include(FetchContent)

find_package(ftxui CONFIG QUIET COMPONENTS screen dom component)

if(NOT ftxui_FOUND)
  FetchContent_Declare(
    ftxui
    GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI.git
    GIT_TAG v5.0.0
  )
  FetchContent_MakeAvailable(ftxui)
endif()

# --- Program ---

add_executable(yagitui
  src/console.cpp
  src/file_entry.cpp
  src/git_process.cpp
  src/main.cpp
  src/operations.cpp
  src/powershell.cpp
  src/repository.cpp
  src/ui.cpp
)

target_compile_definitions(yagitui PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)

target_link_libraries(yagitui
  PRIVATE
    ftxui::screen
    ftxui::dom
    ftxui::component
)

if(MINGW)
  target_compile_options(yagitui PRIVATE -Wall -Wextra)
  # Run without the MinGW runtime DLLs on PATH.
  target_link_options(yagitui PRIVATE -static)
endif()

# The wrapper script expects yagitui.exe in its own folder.
configure_file(scripts/yagitui-commit.ps1 "${CMAKE_CURRENT_BINARY_DIR}" COPYONLY)

# --- Tests ---

if(YAGITUI_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
