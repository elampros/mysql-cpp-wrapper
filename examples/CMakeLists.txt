# Examples are built as part of the ordinary build so that they cannot rot.
#
# Like the tests, they are deliberately not given the C client library's
# include directory: if a public header ever started dragging <mysql.h> in,
# these would stop compiling, which is the point.

add_executable(mysqlw_example_quickstart quickstart.cpp)
target_link_libraries(mysqlw_example_quickstart PRIVATE mysqlw)

add_executable(mysqlw_example_service service.cpp)
target_link_libraries(mysqlw_example_service PRIVATE mysqlw Threads::Threads)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mysqlw_example_quickstart PRIVATE -Wall -Wextra)
    target_compile_options(mysqlw_example_service PRIVATE -Wall -Wextra)
endif()
