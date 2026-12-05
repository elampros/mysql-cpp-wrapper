# The library itself.
#
# Note the include directory split: "include/" is PUBLIC, this directory is
# PRIVATE, and MySQLClient::MySQLClient is linked PRIVATE. That is what keeps
# the C client library out of the consumer's compilation: a service that links
# mysqlw gets no mysql.h on its include path, and so cannot accidentally come
# to depend on it.
set(MYSQLW_SOURCES
        ColumnInfo.cpp
        Connection.cpp
        ConnectionConfig.cpp
        ConnectionPool.cpp
        Error.cpp
        ResultSet.cpp
        Row.cpp
        Statement.cpp
        Transaction.cpp
        Types.cpp
        Value.cpp
        detail/ConnectionHandle.cpp
        detail/ErrorMapping.cpp
        detail/RowLayout.cpp
        detail/StatementImpl.cpp
        detail/ThreadSetup.cpp
        detail/TypeMapping.cpp)

add_library(mysqlw STATIC ${MYSQLW_SOURCES})

target_include_directories(mysqlw
        PUBLIC
        "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
        PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(mysqlw
        PRIVATE
        MySQLClient::MySQLClient
        Threads::Threads)

set_target_properties(mysqlw PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        VERSION ${PROJECT_VERSION})

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mysqlw PRIVATE
            -Wall -Wextra -Wpedantic
            -Wconversion -Wsign-conversion
            -Wold-style-cast -Wcast-qual
            -Wnon-virtual-dtor -Woverloaded-virtual
            -Wdouble-promotion -Wformat=2)
    # gcc 4.8's -Wshadow also fires on constructor parameters that share a name
    # with the member they initialise, which is idiomatic rather than wrong.
    # The warning became useful in 4.9.
    if(NOT (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 4.9))
        target_compile_options(mysqlw PRIVATE -Wshadow)
    endif()
    if(MYSQLW_WERROR)
        target_compile_options(mysqlw PRIVATE -Werror)
    endif()
endif()
