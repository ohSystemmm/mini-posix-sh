cmake_minimum_required(VERSION 3.16)
project(mini-posix-sh LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(msh_core STATIC
    src/lexer.cpp
    src/parser.cpp
    src/expander.cpp
    src/jobs.cpp
    src/builtins.cpp
    src/executor.cpp
    src/shell.cpp
)

target_include_directories(msh_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(msh_core PUBLIC _POSIX_C_SOURCE=200809L)
target_compile_options(msh_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(msh src/main.cpp)
target_link_libraries(msh PRIVATE msh_core)

enable_testing()
add_executable(test_shell tests/test_shell.cpp)
target_link_libraries(test_shell PRIVATE msh_core)
add_test(NAME unit_tests COMMAND test_shell)
add_test(NAME integration_tests COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_integration.sh $<TARGET_FILE:msh>)