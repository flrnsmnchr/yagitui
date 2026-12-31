cmake_minimum_required(VERSION 3.20)

project(yagitui VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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

add_executable(yagitui
  src/main.cpp
)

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
