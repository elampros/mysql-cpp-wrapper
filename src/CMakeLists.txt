# The library itself.
#
# Note the include directory split: "include/" is PUBLIC, this directory is
# PRIVATE, and MySQLClient::MySQLClient is linked PRIVATE. That is what keeps
# the C client library out of the consumer's compilation: a service that links
# mysqlw gets no mysql.h on its include path, and so cannot accidentally come
# to depend on it.
set(MYSQLW_SOURCES
        Error.cpp
        Types.cpp
        Value.cpp)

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
            -Wshadow -Wold-style-cast -Wcast-qual
            -Wnon-virtual-dtor -Woverloaded-virtual
            -Wdouble-promotion -Wformat=2)
    if(MYSQLW_WERROR)
        target_compile_options(mysqlw PRIVATE -Werror)
    endif()
endif()
