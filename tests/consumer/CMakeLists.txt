# A separate project that consumes the installed library exactly as a service
# would: find_package, link the exported target, nothing else.
#
# It is built against an install prefix, not against this source tree, so it
# exercises the installed headers, mysqlwConfig.cmake, the exported target and
# the private linkage of the C client library all at once.
cmake_minimum_required(VERSION 3.10)

project(mysqlw_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(mysqlw REQUIRED)

# The exact form of the no-leakage check.
#
# Whatever include directories a consumer inherits from mysqlw::mysqlw, none of
# them may hold the C client library's headers. That has to be answered
# transitively: the target's own interface includes say nothing, because a
# linked dependency propagates its include directories too.
#
# The distinction that matters is $<LINK_ONLY:...>. That is how CMake records a
# dependency linked PRIVATE into a static library: it contributes to the final
# link and nothing else, so its include directories do not reach consumers.
# An entry without it does reach them. Skipping LINK_ONLY entries is therefore
# not a convenience, it is the whole semantic difference being tested.
function(mysqlw_collect_consumer_includes target accumulated)
    if(NOT TARGET ${target})
        return()
    endif()

    set(found "${${accumulated}}")

    get_target_property(own ${target} INTERFACE_INCLUDE_DIRECTORIES)
    if(own)
        list(APPEND found ${own})
    endif()

    get_target_property(linked ${target} INTERFACE_LINK_LIBRARIES)
    if(linked)
        foreach(dependency IN LISTS linked)
            if(dependency MATCHES "^\\$<LINK_ONLY:")
                # Linked for the final link only; invisible to consumers.
                continue()
            endif()
            if(dependency MATCHES "^\\$<")
                # Some other generator expression, which cannot be resolved
                # here. Reported so that it is never silently ignored.
                message(STATUS "mysqlw leakage check: not inspecting ${dependency}")
                continue()
            endif()
            if(TARGET ${dependency})
                mysqlw_collect_consumer_includes(${dependency} found)
            endif()
        endforeach()
    endif()

    set(${accumulated} "${found}" PARENT_SCOPE)
endfunction()

set(mysqlw_consumer_includes "")
mysqlw_collect_consumer_includes(mysqlw::mysqlw mysqlw_consumer_includes)

foreach(directory IN LISTS mysqlw_consumer_includes)
    foreach(leaked mysql.h mariadb_version.h mysql_version.h my_global.h)
        if(EXISTS "${directory}/${leaked}")
            message(FATAL_ERROR
                    "mysqlw::mysqlw gives its consumers an include directory containing "
                    "${leaked}: ${directory}. The C client library has leaked out.")
        endif()
    endforeach()
endforeach()

message(STATUS "mysqlw leakage check: consumers inherit these include directories, "
        "none holding client headers: ${mysqlw_consumer_includes}")

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE mysqlw::mysqlw)
