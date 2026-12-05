# mysql-cpp-wrapper: a C++11 wrapper around the MariaDB/MySQL C client library.
#
# CMake 3.10 is the floor on purpose: CentOS 7 ships cmake3 3.17 via EPEL and
# that is the oldest platform we support.
cmake_minimum_required(VERSION 3.10)

project(mysqlw
        VERSION 0.1.0
        DESCRIPTION "A C++11 wrapper around the MariaDB/MySQL C client library"
        LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(MYSQLW_BUILD_TESTS     "Build the unit and integration tests" ON)
option(MYSQLW_BUILD_EXAMPLES  "Build the examples"                   ON)
option(MYSQLW_WERROR          "Treat compiler warnings as errors"    OFF)

# ---------------------------------------------------------------------------
# Language level: C++11, no compiler extensions beyond what gcc 4.8 needs.
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------
include(GNUInstallDirs)

find_package(Threads REQUIRED)
find_package(MySQLClient REQUIRED)

# ---------------------------------------------------------------------------
# The library
# ---------------------------------------------------------------------------
add_subdirectory(src)

if(MYSQLW_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(MYSQLW_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# ---------------------------------------------------------------------------
# Install / export
# ---------------------------------------------------------------------------
include(CMakePackageConfigHelpers)

install(TARGETS mysqlw
        EXPORT mysqlwTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

install(DIRECTORY include/mysqlw
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
        FILES_MATCHING PATTERN "*.hpp")

install(EXPORT mysqlwTargets
        FILE mysqlwTargets.cmake
        NAMESPACE mysqlw::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/mysqlw")

write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/mysqlwConfigVersion.cmake"
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion)

configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/mysqlwConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/mysqlwConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/mysqlw")

install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/mysqlwConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/mysqlwConfigVersion.cmake"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/FindMySQLClient.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/mysqlw")

# pkg-config wants one line of space separated flags. CMake hands us a
# semicolon separated list of absolute paths, which written straight into the
# file produces something no consumer can use - and on a platform where the
# client reports a single library, as Ubuntu does, the mistake is invisible.
# CentOS 7 reports seven.
set(mysqlw_dependency_libraries ${MySQLClient_LIBRARIES})
if(CMAKE_THREAD_LIBS_INIT)
    list(APPEND mysqlw_dependency_libraries "${CMAKE_THREAD_LIBS_INIT}")
endif()
if(mysqlw_dependency_libraries)
    list(REMOVE_DUPLICATES mysqlw_dependency_libraries)
endif()

# Absolute paths are turned into -L and -l. Not cosmetic: pkg-config may emit
# arguments it does not recognise as flags ahead of the -l flags, which puts a
# dependency before the library that needs it. A static libmysqlw then fails to
# link, and so does a shared one on a system whose linker defaults to
# --as-needed. Decomposed into -l, the dependencies keep their place after it.
set(mysqlw_pc_search_directories "")
set(mysqlw_pc_link_flags "")
foreach(library IN LISTS mysqlw_dependency_libraries)
    if(library MATCHES "^-")
        list(APPEND mysqlw_pc_link_flags "${library}")
    elseif(IS_ABSOLUTE "${library}")
        get_filename_component(mysqlw_pc_directory "${library}" DIRECTORY)
        get_filename_component(mysqlw_pc_name "${library}" NAME)
        if(mysqlw_pc_name MATCHES "^lib(.+)\\.(so|a|dylib)(\\..+)?$")
            list(APPEND mysqlw_pc_link_flags "-l${CMAKE_MATCH_1}")
            list(FIND CMAKE_CXX_IMPLICIT_LINK_DIRECTORIES "${mysqlw_pc_directory}"
                 mysqlw_pc_is_default)
            if(mysqlw_pc_is_default EQUAL -1)
                list(APPEND mysqlw_pc_search_directories "-L${mysqlw_pc_directory}")
            endif()
        else()
            # Something we cannot take apart with confidence. Passed through as
            # it is, which is at least what CMake itself would link.
            list(APPEND mysqlw_pc_link_flags "${library}")
        endif()
    else()
        list(APPEND mysqlw_pc_link_flags "-l${library}")
    endif()
endforeach()

if(mysqlw_pc_search_directories)
    list(REMOVE_DUPLICATES mysqlw_pc_search_directories)
endif()
set(mysqlw_dependency_libraries ${mysqlw_pc_search_directories} ${mysqlw_pc_link_flags})
string(REPLACE ";" " " mysqlw_dependency_libraries "${mysqlw_dependency_libraries}")

# Where those belong depends on how this library was built. Linking against a
# shared libmysqlw does not require its dependencies, so they go in
# Libs.private, which is what `pkg-config --static` asks for. A static
# libmysqlw carries no dependency information at all, so a consumer needs them
# on the ordinary line or the link fails.
if(BUILD_SHARED_LIBS)
    set(MYSQLW_PC_LIBS_EXTRA "")
    set(MYSQLW_PC_LIBS_PRIVATE "${mysqlw_dependency_libraries}")
else()
    set(MYSQLW_PC_LIBS_EXTRA "${mysqlw_dependency_libraries}")
    set(MYSQLW_PC_LIBS_PRIVATE "${mysqlw_dependency_libraries}")
endif()

configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/mysqlw.pc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/mysqlw.pc"
        @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/mysqlw.pc"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
