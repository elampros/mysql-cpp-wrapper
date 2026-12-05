# Tests.
#
# Two executables:
#   mysqlw_unit_tests         - no database needed, always run
#   mysqlw_integration_tests  - needs a live server, run when one is configured
#
# Neither target is given the C client library's include directory. That is
# deliberate: it makes the "no raw MySQL in the public API" rule structural,
# because a public header that included <mysql.h> would not compile here.

set(MYSQLW_UNIT_TEST_SOURCES
        TestMain.cpp
        unit/NullableTests.cpp
        unit/TypesTests.cpp
        unit/ValueTests.cpp)

add_executable(mysqlw_unit_tests ${MYSQLW_UNIT_TEST_SOURCES})
target_include_directories(mysqlw_unit_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(mysqlw_unit_tests PRIVATE mysqlw)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mysqlw_unit_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME unit COMMAND mysqlw_unit_tests)

add_test(NAME header_isolation
        COMMAND "${CMAKE_COMMAND}"
        "-DMYSQLW_INCLUDE_DIR=${PROJECT_SOURCE_DIR}/include"
        -P "${PROJECT_SOURCE_DIR}/cmake/CheckHeaderIsolation.cmake")
