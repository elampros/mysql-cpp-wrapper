# FindMySQLClient.cmake
#
# Locates the MariaDB/MySQL C client library and exposes it as the imported
# target MySQLClient::MySQLClient.
#
# Lookup order (first hit wins):
#   1. MYSQLW_MYSQL_CONFIG  - path to mariadb_config / mysql_config, if given
#   2. mariadb_config, then mysql_config, from PATH
#   3. pkg-config: libmariadb, mariadb, mysqlclient
#   4. plain find_path / find_library
#
# On CentOS 7 the base repository provides mariadb-devel (5.5.x), which
# installs /usr/bin/mysql_config - case 2.
#
# Variables set:
#   MySQLClient_FOUND
#   MySQLClient_INCLUDE_DIRS
#   MySQLClient_LIBRARIES
#   MySQLClient_VERSION       (when the config tool or pkg-config reports one)
#   MySQLClient_FLAVOUR       "MariaDB" or "MySQL" or "unknown"

include(FindPackageHandleStandardArgs)

set(_mysqlw_include_dirs "")
set(_mysqlw_libraries "")
set(_mysqlw_version "")
set(_mysqlw_source "")

# --- 1 & 2: the *_config helper tool ---------------------------------------
if(NOT MySQLClient_LIBRARIES)
    if(MYSQLW_MYSQL_CONFIG)
        set(_mysqlw_config "${MYSQLW_MYSQL_CONFIG}")
    else()
        find_program(_mysqlw_config
                NAMES mariadb_config mysql_config
                DOC "Path to mariadb_config or mysql_config")
    endif()

    if(_mysqlw_config)
        execute_process(COMMAND "${_mysqlw_config}" --include
                OUTPUT_VARIABLE _cfg_include
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET RESULT_VARIABLE _cfg_rc_inc)
        execute_process(COMMAND "${_mysqlw_config}" --libs
                OUTPUT_VARIABLE _cfg_libs
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET RESULT_VARIABLE _cfg_rc_libs)
        execute_process(COMMAND "${_mysqlw_config}" --version
                OUTPUT_VARIABLE _cfg_version
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET)

        if(_cfg_rc_inc EQUAL 0 AND _cfg_rc_libs EQUAL 0)
            # "--include" yields something like "-I/usr/include/mysql"
            string(REPLACE " " ";" _cfg_include_list "${_cfg_include}")
            foreach(_flag IN LISTS _cfg_include_list)
                string(STRIP "${_flag}" _flag)
                if(_flag MATCHES "^-I(.+)$")
                    list(APPEND _mysqlw_include_dirs "${CMAKE_MATCH_1}")
                endif()
            endforeach()

            # "--libs" yields something like "-L/usr/lib64/mysql -lmysqlclient -lpthread -lm"
            string(REPLACE " " ";" _cfg_libs_list "${_cfg_libs}")
            set(_cfg_lib_dirs "")
            set(_cfg_lib_names "")
            foreach(_flag IN LISTS _cfg_libs_list)
                string(STRIP "${_flag}" _flag)
                if(_flag MATCHES "^-L(.+)$")
                    list(APPEND _cfg_lib_dirs "${CMAKE_MATCH_1}")
                elseif(_flag MATCHES "^-l(.+)$")
                    list(APPEND _cfg_lib_names "${CMAKE_MATCH_1}")
                elseif(_flag STREQUAL "")
                    # skip
                else()
                    # pass through -pthread and friends
                    list(APPEND _mysqlw_libraries "${_flag}")
                endif()
            endforeach()

            foreach(_name IN LISTS _cfg_lib_names)
                # Resolve to a full path where we can, so the link line does not
                # depend on the caller's library search path.
                find_library(_mysqlw_lib_${_name}
                        NAMES "${_name}"
                        HINTS ${_cfg_lib_dirs})
                if(_mysqlw_lib_${_name})
                    list(APPEND _mysqlw_libraries "${_mysqlw_lib_${_name}}")
                else()
                    list(APPEND _mysqlw_libraries "${_name}")
                endif()
            endforeach()

            set(_mysqlw_version "${_cfg_version}")
            set(_mysqlw_source "${_mysqlw_config}")
        endif()
    endif()
endif()

# --- 3: pkg-config ----------------------------------------------------------
if(NOT _mysqlw_libraries)
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        foreach(_mod libmariadb mariadb mysqlclient)
            if(NOT _mysqlw_libraries)
                pkg_check_modules(_mysqlw_pc QUIET "${_mod}")
                if(_mysqlw_pc_FOUND)
                    set(_mysqlw_include_dirs ${_mysqlw_pc_INCLUDE_DIRS})
                    set(_mysqlw_libraries    ${_mysqlw_pc_LINK_LIBRARIES})
                    set(_mysqlw_version      "${_mysqlw_pc_VERSION}")
                    set(_mysqlw_source       "pkg-config ${_mod}")
                endif()
            endif()
        endforeach()
    endif()
endif()

# --- 4: brute force ---------------------------------------------------------
if(NOT _mysqlw_libraries)
    find_path(_mysqlw_inc_dir
            NAMES mysql.h
            PATH_SUFFIXES mysql mariadb mysql8 mariadb-10)
    find_library(_mysqlw_lib
            NAMES mariadb mariadbclient mysqlclient mysqlclient_r
            PATH_SUFFIXES mysql mariadb)
    if(_mysqlw_inc_dir AND _mysqlw_lib)
        set(_mysqlw_include_dirs "${_mysqlw_inc_dir}")
        set(_mysqlw_libraries    "${_mysqlw_lib}")
        set(_mysqlw_source       "find_library")
    endif()
endif()

# --- Flavour detection ------------------------------------------------------
set(_mysqlw_flavour "unknown")
foreach(_dir IN LISTS _mysqlw_include_dirs)
    if(EXISTS "${_dir}/mariadb_version.h")
        set(_mysqlw_flavour "MariaDB")
    elseif(EXISTS "${_dir}/mysql_version.h" AND _mysqlw_flavour STREQUAL "unknown")
        file(STRINGS "${_dir}/mysql_version.h" _vh REGEX "MariaDB" LIMIT_COUNT 1)
        if(_vh)
            set(_mysqlw_flavour "MariaDB")
        else()
            set(_mysqlw_flavour "MySQL")
        endif()
    endif()
endforeach()

set(MySQLClient_INCLUDE_DIRS "${_mysqlw_include_dirs}" CACHE STRING "MySQL/MariaDB client include directories" FORCE)
set(MySQLClient_LIBRARIES    "${_mysqlw_libraries}"    CACHE STRING "MySQL/MariaDB client link libraries" FORCE)
set(MySQLClient_VERSION      "${_mysqlw_version}"      CACHE STRING "MySQL/MariaDB client version" FORCE)
set(MySQLClient_FLAVOUR      "${_mysqlw_flavour}"      CACHE STRING "MySQL/MariaDB client flavour" FORCE)
mark_as_advanced(MySQLClient_INCLUDE_DIRS MySQLClient_LIBRARIES MySQLClient_VERSION MySQLClient_FLAVOUR)

find_package_handle_standard_args(MySQLClient
        REQUIRED_VARS MySQLClient_LIBRARIES MySQLClient_INCLUDE_DIRS
        VERSION_VAR MySQLClient_VERSION)

if(MySQLClient_FOUND AND NOT TARGET MySQLClient::MySQLClient)
    add_library(MySQLClient::MySQLClient INTERFACE IMPORTED)
    set_target_properties(MySQLClient::MySQLClient PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${MySQLClient_INCLUDE_DIRS}"
            INTERFACE_LINK_LIBRARIES "${MySQLClient_LIBRARIES}")
    if(NOT MySQLClient_FIND_QUIETLY)
        message(STATUS "MySQLClient: ${MySQLClient_FLAVOUR} ${MySQLClient_VERSION} (via ${_mysqlw_source})")
    endif()
endif()
