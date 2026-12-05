// The failures that only happen when two things run at once, and the ones that
// only happen when the server goes away. These are the errors a service most
// needs to be able to tell apart, so they are tested rather than assumed.
#include "IntegrationSupport.hpp"

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace mysqlw;
using mysqlw::test::testConfig;

MYSQLW_TEST(Concurrency, aDeadlockIsReportedAsOneAndIsRetryable) {
    MYSQLW_REQUIRE_DATABASE();

    Connection setup(testConfig());
    test::TestTable table(setup, "mysqlw_deadlock", "id INT PRIMARY KEY, n INT NOT NULL");
    setup.execute("INSERT INTO mysqlw_deadlock VALUES (1, 0), (2, 0)");

    Connection first(testConfig());
    Connection second(testConfig());

    std::atomic<int> deadlocks(0);
    std::atomic<int> readyCount(0);

    // Each side locks one row, waits for the other to do the same, then
    // reaches for the other's row. One of them must lose.
    const auto worker = [&](Connection& connection, int firstId, int secondId) {
        try {
            Transaction transaction = connection.begin();
            connection.execute("UPDATE mysqlw_deadlock SET n = n + 1 WHERE id = ?", firstId);

            ++readyCount;
            while (readyCount < 2) { std::this_thread::yield(); }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));

            connection.execute("UPDATE mysqlw_deadlock SET n = n + 1 WHERE id = ?", secondId);
            transaction.commit();
        } catch (const DeadlockError& error) {
            ++deadlocks;
            // The server has already rolled this transaction back, and
            // replaying it is the correct response.
            MYSQLW_CHECK(error.isRetryable());
            MYSQLW_CHECK(error.category() == ErrorCategory::Deadlock);
            MYSQLW_CHECK_EQUAL(error.nativeCode(), 1213u);
        } catch (const LockTimeoutError& error) {
            // A slow server may time the lock out before detecting the cycle.
            ++deadlocks;
            MYSQLW_CHECK(error.isRetryable());
        } catch (const Error& error) {
            MYSQLW_CHECK_EQUAL(std::string("no other error was expected"),
                               std::string(error.what()));
        }
    };

    std::thread one([&]() { worker(first, 1, 2); });
    std::thread two([&]() { worker(second, 2, 1); });
    one.join();
    two.join();

    MYSQLW_CHECK_EQUAL(deadlocks.load(), 1);

    // Both connections are usable afterwards.
    MYSQLW_CHECK(first.ping());
    MYSQLW_CHECK(second.ping());
}

MYSQLW_TEST(Concurrency, aLockWaitTimeoutIsReportedAsOne) {
    MYSQLW_REQUIRE_DATABASE();

    Connection holder(testConfig());
    test::TestTable table(holder, "mysqlw_locktimeout", "id INT PRIMARY KEY, n INT NOT NULL");
    holder.execute("INSERT INTO mysqlw_locktimeout VALUES (1, 0)");

    ConnectionConfig impatient = testConfig();
    impatient.addInitCommand("SET SESSION innodb_lock_wait_timeout = 1");
    Connection waiter(impatient);

    Transaction held = holder.begin();
    holder.execute("UPDATE mysqlw_locktimeout SET n = 1 WHERE id = 1");

    try {
        Transaction blocked = waiter.begin();
        waiter.execute("UPDATE mysqlw_locktimeout SET n = 2 WHERE id = 1");
        MYSQLW_CHECK(false);  // the row is locked, so this cannot succeed
    } catch (const LockTimeoutError& error) {
        MYSQLW_CHECK(error.category() == ErrorCategory::LockTimeout);
        MYSQLW_CHECK_EQUAL(error.nativeCode(), 1205u);
        MYSQLW_CHECK(error.isRetryable());
    }

    held.rollback();
    MYSQLW_CHECK(waiter.ping());
}

MYSQLW_TEST(Concurrency, aKilledConnectionIsReportedAsLostAndMarkedBroken) {
    MYSQLW_REQUIRE_DATABASE();

    Connection victim(testConfig());
    Connection assassin(testConfig());

    const uint64_t victimId = victim.connectionId();
    MYSQLW_CHECK(victimId != 0);

    assassin.execute("KILL " + std::to_string(victimId));
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    try {
        victim.query("SELECT 1");
        // Some client versions notice only on the second attempt.
        victim.query("SELECT 1");
        MYSQLW_CHECK(false);
    } catch (const ConnectionError& error) {
        MYSQLW_CHECK(error.category() == ErrorCategory::Connection);
        // Lost connections are worth retrying: the work is gone, not wrong.
        MYSQLW_CHECK(error.isRetryable());
    }

    // The wrapper now knows this connection cannot be trusted, which is what
    // stops the pool from handing it out again.
    MYSQLW_CHECK(victim.isBroken());
    MYSQLW_CHECK(!victim.isOpen());
    MYSQLW_CHECK(!victim.ping());

    // Preparing on a connection known to be broken fails up front.
    MYSQLW_CHECK_THROWS_AS(victim.prepare("SELECT 1"), ConnectionError);
}

MYSQLW_TEST(Concurrency, autoReconnectIsOffSoALostConnectionStaysLost) {
    MYSQLW_REQUIRE_DATABASE();

    Connection victim(testConfig());
    Connection assassin(testConfig());

    MYSQLW_CHECK(!victim.config().autoReconnect());

    assassin.execute("KILL " + std::to_string(victim.connectionId()));
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // With auto-reconnect on, this would quietly succeed on a brand new
    // session, having silently dropped any transaction, temporary table and
    // session setting the caller had. We would much rather it failed.
    bool reported = false;
    try {
        victim.query("SELECT 1");
        victim.query("SELECT 1");
    } catch (const ConnectionError&) {
        reported = true;
    }
    MYSQLW_CHECK(reported);
}

MYSQLW_TEST(Concurrency, manyThreadsEachWithTheirOwnConnection) {
    MYSQLW_REQUIRE_DATABASE();

    Connection setup(testConfig());
    test::TestTable table(setup, "mysqlw_threads",
                          "id INT AUTO_INCREMENT PRIMARY KEY,"
                          "worker INT NOT NULL,"
                          "n INT NOT NULL");

    const int workerCount = 8;
    const int perWorker = 50;
    std::atomic<int> failures(0);

    std::vector<std::thread> workers;
    for (int worker = 0; worker < workerCount; ++worker) {
        workers.push_back(std::thread([&, worker]() {
            try {
                Connection connection(testConfig());
                Statement insert =
                    connection.prepare("INSERT INTO mysqlw_threads (worker, n) VALUES (?, ?)");
                for (int index = 0; index < perWorker; ++index) {
                    insert.execute(worker, index);
                }
            } catch (...) {
                ++failures;
            }
        }));
    }
    for (std::size_t index = 0; index < workers.size(); ++index) { workers[index].join(); }

    MYSQLW_CHECK_EQUAL(failures.load(), 0);
    MYSQLW_CHECK_EQUAL(setup.query("SELECT COUNT(*) FROM mysqlw_threads").scalar<int64_t>(),
                       static_cast<int64_t>(workerCount * perWorker));
}
