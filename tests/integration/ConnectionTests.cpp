#include "IntegrationSupport.hpp"

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

using namespace mysqlw;
using mysqlw::test::testConfig;

MYSQLW_TEST(Connection, connectsAndReportsTheServer) {
    MYSQLW_REQUIRE_DATABASE();

    Connection connection(testConfig());
    MYSQLW_CHECK(connection.isOpen());
    MYSQLW_CHECK(!connection.isBroken());
    MYSQLW_CHECK(!connection.serverVersion().empty());
    MYSQLW_CHECK(connection.serverVersionNumber() > 0);
    MYSQLW_CHECK(connection.connectionId() != 0);
    MYSQLW_CHECK(connection.ping());
}

MYSQLW_TEST(Connection, theWrongPasswordIsAConnectionError) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionConfig config = testConfig();
    config.password("certainly not the password");

    try {
        Connection connection(config);
        MYSQLW_CHECK(false);  // should not get here
    } catch (const ConnectionError& error) {
        MYSQLW_CHECK(error.category() == ErrorCategory::Connection);
        MYSQLW_CHECK(error.nativeCode() != 0);
        // Access denied is not worth retrying.
        MYSQLW_CHECK(!error.isRetryable());
        // The message must never contain the password.
        MYSQLW_CHECK(std::string(error.what()).find("certainly not") == std::string::npos);
    }
}

MYSQLW_TEST(Connection, anUnreachableHostIsAConnectionError) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionConfig config = testConfig();
    config.unixSocket("").host("127.0.0.1").port(1).connectTimeout(std::chrono::seconds(2));

    MYSQLW_CHECK_THROWS_AS(Connection(config), ConnectionError);
}

MYSQLW_TEST(Connection, aConfigurationThatDescribesNothingIsRejectedBeforeAnyIo) {
    ConnectionConfig config;
    config.host("").unixSocket("");
    MYSQLW_CHECK_THROWS_AS(Connection(config), UsageError);

    ConnectionConfig badCharset = testConfig();
    badCharset.charset("utf8mb4; DROP TABLE x");
    MYSQLW_CHECK_THROWS_AS(Connection(badCharset), UsageError);
}

MYSQLW_TEST(Connection, theDefaultsAreTheStrictOnes) {
    MYSQLW_REQUIRE_DATABASE();

    Connection connection(testConfig());

    const std::string mode = connection.query("SELECT @@session.sql_mode").scalar<std::string>();
    MYSQLW_CHECK(mode.find("STRICT_ALL_TABLES") != std::string::npos);

    const std::string charset =
        connection.query("SELECT @@session.character_set_client").scalar<std::string>();
    MYSQLW_CHECK_EQUAL(charset, std::string("utf8mb4"));
}

MYSQLW_TEST(Connection, strictModeTurnsATruncatedWriteIntoAnError) {
    MYSQLW_REQUIRE_DATABASE();

    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_strict", "value VARCHAR(4) NOT NULL");

    MYSQLW_CHECK_NOTHROW(connection.execute("INSERT INTO mysqlw_strict VALUES (?)", "abcd"));

    // Without strict mode this would silently store "abcd" and carry on.
    try {
        connection.execute("INSERT INTO mysqlw_strict VALUES (?)", "abcdefgh");
        MYSQLW_CHECK(false);
    } catch (const Error& error) {
        MYSQLW_CHECK(error.category() == ErrorCategory::Truncation);
        MYSQLW_CHECK(!error.isRetryable());
    }

    MYSQLW_CHECK_EQUAL(connection.query("SELECT COUNT(*) FROM mysqlw_strict").scalar<int64_t>(),
                       static_cast<int64_t>(1));
}

MYSQLW_TEST(Connection, usingOneConnectionFromTwoThreadsIsRefusedNotTolerated) {
    MYSQLW_REQUIRE_DATABASE();

    Connection connection(testConfig());

    // One thread holds the connection busy with a slow statement while the
    // other tries to use it. Without the guard this corrupts the protocol.
    std::atomic<bool> sawUsageError(false);
    std::atomic<bool> busyStarted(false);

    std::thread busy([&]() {
        try {
            busyStarted = true;
            connection.query("SELECT SLEEP(1)");
        } catch (...) {
            // Either thread may be the one that loses the race.
        }
    });

    while (!busyStarted) { std::this_thread::yield(); }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    try {
        connection.query("SELECT 1");
    } catch (const UsageError&) {
        sawUsageError = true;
    } catch (...) {
    }

    busy.join();
    MYSQLW_CHECK(sawUsageError);
    MYSQLW_CHECK(connection.ping());
}

MYSQLW_TEST(Connection, closingWhileAStatementIsAliveThrowsRatherThanCrashes) {
    MYSQLW_REQUIRE_DATABASE();

    Connection connection(testConfig());
    Statement statement = connection.prepare("SELECT 1");
    MYSQLW_CHECK_NOTHROW(statement.query());

    connection.close();
    MYSQLW_CHECK(!connection.isOpen());

    // The statement's native handle was closed with the connection, so using
    // it must be an error rather than a use-after-free.
    MYSQLW_CHECK_THROWS_AS(statement.query(), UsageError);
}

MYSQLW_TEST(Connection, aStatementKeepsItsConnectionAliveAfterTheConnectionObjectIsGone) {
    MYSQLW_REQUIRE_DATABASE();

    Statement statement = [&]() {
        Connection connection(testConfig());
        return connection.prepare("SELECT 42");
    }();  // The Connection object is destroyed here.

    // The handle is shared, so the statement is still usable.
    MYSQLW_CHECK_EQUAL(statement.query().scalar<int64_t>(), static_cast<int64_t>(42));
}

MYSQLW_TEST(Connection, movingAConnectionLeavesTheSourceUnusableButSafe) {
    MYSQLW_REQUIRE_DATABASE();

    Connection first(testConfig());
    Connection second(std::move(first));

    MYSQLW_CHECK(second.isOpen());
    MYSQLW_CHECK(!first.isOpen());
    MYSQLW_CHECK_THROWS_AS(first.query("SELECT 1"), UsageError);
    MYSQLW_CHECK_EQUAL(second.query("SELECT 7").scalar<int64_t>(), static_cast<int64_t>(7));
}

MYSQLW_TEST(Connection, initCommandsRunOnConnect) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionConfig config = testConfig();
    config.addInitCommand("SET SESSION group_concat_max_len = 4096");

    Connection connection(config);
    MYSQLW_CHECK_EQUAL(
        connection.query("SELECT @@session.group_concat_max_len").scalar<int64_t>(),
        static_cast<int64_t>(4096));
}

MYSQLW_TEST(Connection, aTimeZoneCanBePinned) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionConfig config = testConfig();
    config.timeZone(Nullable<std::string>(std::string("+00:00")));

    Connection connection(config);
    MYSQLW_CHECK_EQUAL(connection.query("SELECT @@session.time_zone").scalar<std::string>(),
                       std::string("+00:00"));
}

MYSQLW_TEST(Connection, aSessionSettingWithPunctuationInItIsRefused) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionConfig config = testConfig();
    config.timeZone(Nullable<std::string>(std::string("+00:00'; DROP TABLE x; --")));

    MYSQLW_CHECK_THROWS_AS(Connection(config), UsageError);
}
