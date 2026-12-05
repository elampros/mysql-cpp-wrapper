# Fails when a public header mentions the C client library.
#
# The whole point of this project is that service code never sees raw MySQL
# elements, so this is a load-bearing test rather than a style check. Run it
# with:  cmake -DMYSQLW_INCLUDE_DIR=<dir> -P CheckHeaderIsolation.cmake
#
# A second, structural guarantee exists alongside this one: the test and
# example targets link mysqlw but are never given the client library's include
# directory, so a public header that included <mysql.h> would fail to compile.

if(NOT MYSQLW_INCLUDE_DIR)
    message(FATAL_ERROR "MYSQLW_INCLUDE_DIR must be set")
endif()

file(GLOB_RECURSE headers "${MYSQLW_INCLUDE_DIR}/*.hpp" "${MYSQLW_INCLUDE_DIR}/*.h")

if(NOT headers)
    message(FATAL_ERROR "no public headers found under ${MYSQLW_INCLUDE_DIR}")
endif()

set(offences "")

foreach(header IN LISTS headers)
    file(STRINGS "${header}" lines)
    set(lineNumber 0)
    foreach(line IN LISTS lines)
        math(EXPR lineNumber "${lineNumber} + 1")

        # Identifiers and headers that would mean the C API has leaked out.
        if(line MATCHES "#[ \t]*include[ \t]*[<\"](mysql|mariadb)($|[^A-Za-z0-9_])" OR
           line MATCHES "(^|[^A-Za-z0-9_])(MYSQL|MYSQL_[A-Z_]+|MYSQL_RES|MYSQL_STMT|MYSQL_BIND|MYSQL_FIELD|MYSQL_ROW|MYSQL_TIME|my_bool|my_ulonglong|st_mysql[A-Za-z_]*)([^A-Za-z0-9_]|$)")
            # A prose mention in a comment is fine; code is not.
            string(STRIP "${line}" stripped)
            if(NOT stripped MATCHES "^(//|\\*|/\\*)")
                list(APPEND offences "${header}:${lineNumber}: ${line}")
            endif()
        endif()
    endforeach()
endforeach()

if(offences)
    message("The public headers leak the C client library:")
    foreach(offence IN LISTS offences)
        message("  ${offence}")
    endforeach()
    message(FATAL_ERROR "header isolation check failed")
endif()

list(LENGTH headers headerCount)
message(STATUS "header isolation: ${headerCount} public headers, no C client library references")
