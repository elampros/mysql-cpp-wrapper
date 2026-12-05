# mysql-cpp-wrapper: a C++11 wrapper around the MariaDB/MySQL C client library.
#
# CMake 3.10 is the floor on purpose: CentOS 7 ships cmake3 3.17 via EPEL and
# that is the oldest platform we support.
cmake_minimum_required(VERSION 3.10)

project(mysqlw
        VERSION 0.1.0
        DESCRIPTION "C++11 wrapper around the MariaDB/MySQL C client library"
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

configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/mysqlw.pc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/mysqlw.pc"
        @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/mysqlw.pc"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
