find_package(Python3 COMPONENTS Interpreter)

if(NOT Python3_Interpreter_FOUND)
  message(WARNING "Python 3 was not found, the regression tests are not available")
  return()
endif()

add_executable(console_driver console_driver.cpp)

# Pseudo consoles need Windows 10 1809 or newer.
target_compile_definitions(console_driver PRIVATE _WIN32_WINNT=0x0A00 NTDDI_VERSION=0x0A000006)

if(MINGW)
  target_compile_options(console_driver PRIVATE -Wall -Wextra)
  target_link_options(console_driver PRIVATE -municode -static)
endif()

# Every test_*.py file is one CTest test, so that "ctest -j" runs them in parallel.
file(GLOB test_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/test_*.py")

foreach(test_file IN LISTS test_files)
  get_filename_component(test_name "${test_file}" NAME_WE)
  add_test(NAME ${test_name} COMMAND Python3::Interpreter -B "${test_file}")
  set_tests_properties(${test_name} PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "YAGITUI_EXE=$<TARGET_FILE:yagitui>;CONSOLE_DRIVER_EXE=$<TARGET_FILE:console_driver>"
  )
endforeach()
