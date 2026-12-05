// A service, as far as this library is concerned.
//
// What matters here is as much what compiles as what runs: this file links
// mysqlw::mysqlw and uses the whole public API, and the C client library is
// nowhere in its compilation.
#include "mysqlw/mysqlw.hpp"

#include <iostream>
#include <string>

// On every platform we support, the client library's headers live in a
// subdirectory - /usr/include/mysql/ or /usr/include/mariadb/ - so <mysql.h>
// is reachable only through an -I naming that directory. If it can be found
// from here, the exported target has handed its consumers that include path,
// which is the one thing this library exists to prevent.
//
// Note what is deliberately NOT checked: <mysql/mysql.h>. A package can leave
// /usr/include/mysql/ on the default search path for compatibility, and on
// Ubuntu libmariadb-dev does exactly that, so that form is reachable from any
// compilation on such a system and says nothing about us. The exact check
// lives in this directory's CMakeLists.txt, which inspects the exported
// target's include directories directly.
#if defined(__has_include)
#if __has_include(<mysql.h>)
#error "mysql.h is reachable from a consumer: the C client library has leaked out of mysqlw"
#endif
#endif

namespace {

/// Touches enough of the API that a missing symbol or a broken installed
/// header shows up at build time rather than later.
void useTheWholeSurface() {
    mysqlw::setLogHandler([](const std::string& message) { std::cerr << message << "\n"; });

    mysqlw::ConnectionConfig config;
    config.host("127.0.0.1")
        .port(3306)
        .user("someone")
        .password("secret")
        .database("somewhere")
        .charset("utf8mb4")
        .connectTimeout(std::chrono::seconds(5))
        .sqlMode(mysqlw::Nullable<std::string>(std::string("STRICT_ALL_TABLES")))
        .addInitCommand("SET SESSION wait_timeout = 600");

    // The password must never appear in anything we might log.
    const std::string described = config.toSafeString();
    if (described.find("secret") != std::string::npos) {
        std::cerr << "the connection description leaked the password\n";
        std::exit(1);
    }

    // The value types and their conversion rules, none of which need a server.
    const mysqlw::Value number(static_cast<int64_t>(300));
    if (number.get<int>() != 300) { std::exit(1); }

    bool refused = false;
    try {
        number.get<signed char>();
    } catch (const mysqlw::OutOfRangeError&) {
        refused = true;
    }
    if (!refused) { std::exit(1); }

    const mysqlw::Decimal amount("1234.5600");
    if (amount != mysqlw::Decimal("1234.56")) { std::exit(1); }

    const mysqlw::Date date(2026, 12, 5);
    const mysqlw::Time time(838, 59, 59, 0, true);
    const mysqlw::DateTime dateTime(date, 20, 15, 1);
    if (date.toString() != "2026-12-05") { std::exit(1); }
    if (time.toString() != "-838:59:59") { std::exit(1); }
    if (dateTime.toString() != "2026-12-05 20:15:01") { std::exit(1); }

    const mysqlw::Blob blob = mysqlw::Blob::fromString(std::string("a\0b", 3));
    if (blob.size() != 3) { std::exit(1); }

    mysqlw::Nullable<int> absent;
    if (absent.valueOr(-1) != -1) { std::exit(1); }

    // The library's own identity, which needs no connection either.
    std::cout << "mysqlw built against client " << mysqlw::Library::clientVersion()
              << ", thread safe: " << (mysqlw::Library::isThreadSafe() ? "yes" : "no") << "\n";

    // Names that must exist for a service to compile against them. A
    // connection is not opened, so this stays a build-time check.
    (void)sizeof(mysqlw::Connection);
    (void)sizeof(mysqlw::Statement);
    (void)sizeof(mysqlw::ResultSet);
    (void)sizeof(mysqlw::Row);
    (void)sizeof(mysqlw::Transaction);
    (void)sizeof(mysqlw::Savepoint);
    (void)sizeof(mysqlw::ConnectionPool);
    (void)sizeof(mysqlw::PooledConnection);
    (void)sizeof(mysqlw::ColumnInfo);
    (void)mysqlw::toString(mysqlw::IsolationLevel::Serializable);
    (void)mysqlw::toString(mysqlw::ErrorCategory::Deadlock);
    (void)mysqlw::toString(mysqlw::ColumnType::VarChar);
    (void)mysqlw::toString(mysqlw::ValueType::Decimal);
}

} // namespace

int main() {
    useTheWholeSurface();
    std::cout << "the consumer built and ran against the installed library\n";
    return 0;
}
