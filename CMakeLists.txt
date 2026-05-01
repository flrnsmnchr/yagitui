cmake_minimum_required(VERSION 3.20)

project(ttgg VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(ftxui CONFIG REQUIRED COMPONENTS screen dom component)

add_executable(ttgg
  src/main.cpp
)

target_link_libraries(ttgg
  PRIVATE
    ftxui::screen
    ftxui::dom
    ftxui::component
)

if(MINGW)
  target_link_libraries(ttgg PRIVATE stdc++fs)
endif()
