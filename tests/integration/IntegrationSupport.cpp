#include "IntegrationSupport.hpp"

#include <cstdlib>
#include <sstream>

namespace mysqlw {
namespace test {
namespace {

std::string environmentOr(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    if (value == NULL || value[0] == '\0') { return fallback; }
    return std::string(value);
}

} // namespace

bool databaseConfigured() {
    return !environmentOr("MYSQLW_TEST_DATABASE", std::string()).empty();
}

ConnectionConfig testConfig() {
    ConnectionConfig config;
    config.host(environmentOr("MYSQLW_TEST_HOST", "127.0.0.1"))
        .user(environmentOr("MYSQLW_TEST_USER", "mysqlw"))
        .password(environmentOr("MYSQLW_TEST_PASSWORD", "mysqlw"))
        .database(environmentOr("MYSQLW_TEST_DATABASE", std::string()))
        .connectTimeout(std::chrono::seconds(10));

    const std::string port = environmentOr("MYSQLW_TEST_PORT", "3307");
    config.port(static_cast<uint16_t>(std::atoi(port.c_str())));

    const std::string socket = environmentOr("MYSQLW_TEST_SOCKET", std::string());
    if (!socket.empty()) { config.unixSocket(socket); }

    return config;
}

std::string testTarget() { return testConfig().toSafeString(); }

TestTable::TestTable(Connection& connection, const std::string& name, const std::string& definition)
    : connection_(connection), name_(name) {
    // The name comes from the test source, never from data.
    connection_.execute("DROP TABLE IF EXISTS " + name_);
    // The charset is stated rather than inherited: MariaDB 5.5 defaults new
    // tables to latin1, and a utf8mb4 connection writing into a latin1 column
    // fails on anything outside it. Real schemas declare this too.
    connection_.execute("CREATE TABLE " + name_ + " (" + definition +
                        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
}

TestTable::~TestTable() {
    try {
        connection_.execute("DROP TABLE IF EXISTS " + name_);
    } catch (...) {
        // A test that has already failed should not fail again on the way out.
    }
}

} // namespace test
} // namespace mysqlw
