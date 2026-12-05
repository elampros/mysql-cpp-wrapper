// Shared scaffolding for the tests that need a live server.
//
// The server is described by environment variables, so that the same binary
// can be pointed at MariaDB 10.11, at the 5.5 that matches the CentOS 7 era,
// or at whatever a developer has running:
//
//   MYSQLW_TEST_HOST      default 127.0.0.1
//   MYSQLW_TEST_PORT      default 3307 (the docker-compose port)
//   MYSQLW_TEST_SOCKET    a unix socket path, used instead of host and port
//   MYSQLW_TEST_USER      default mysqlw
//   MYSQLW_TEST_PASSWORD  default mysqlw
//   MYSQLW_TEST_DATABASE  required; without it every test here skips
#ifndef MYSQLW_TESTS_INTEGRATIONSUPPORT_HPP
#define MYSQLW_TESTS_INTEGRATIONSUPPORT_HPP

#include <string>

#include "Test.hpp"
#include "mysqlw/mysqlw.hpp"

namespace mysqlw {
namespace test {

/// True when MYSQLW_TEST_DATABASE names a database to test against.
bool databaseConfigured();

/// The configuration the environment describes.
ConnectionConfig testConfig();

/// "mysqlw@127.0.0.1:3307/mysqlw_test", for skip messages.
std::string testTarget();

/// Creates a table for one test and drops it again afterwards, whether the
/// test passed, failed or threw.
class TestTable {
public:
    /// `definition` is the part inside the parentheses of CREATE TABLE.
    TestTable(Connection& connection, const std::string& name, const std::string& definition);
    ~TestTable();

    const std::string& name() const { return name_; }

private:
    TestTable(const TestTable&);
    TestTable& operator=(const TestTable&);

    Connection& connection_;
    std::string name_;
};

/// Ends the test as skipped when no database is configured.
#define MYSQLW_REQUIRE_DATABASE()                                                      \
    do {                                                                               \
        if (!::mysqlw::test::databaseConfigured()) {                                   \
            MYSQLW_SKIP("no test database configured; set MYSQLW_TEST_DATABASE");       \
        }                                                                              \
    } while (false)

/// Ends the test as skipped when the server is older than `minimum`, given as
/// major * 10000 + minor * 100 + patch.
#define MYSQLW_REQUIRE_SERVER(connection, minimum, feature)                            \
    do {                                                                               \
        if ((connection).serverVersionNumber() < (minimum)) {                          \
            MYSQLW_SKIP(std::string("this server is too old for ") + (feature));        \
        }                                                                              \
    } while (false)

} // namespace test
} // namespace mysqlw

#endif // MYSQLW_TESTS_INTEGRATIONSUPPORT_HPP
