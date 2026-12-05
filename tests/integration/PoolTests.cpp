#include "IntegrationSupport.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <vector>

using namespace mysqlw;
using mysqlw::test::testConfig;

namespace {

ConnectionPool::Options smallPool(std::size_t maximumSize) {
    ConnectionPool::Options options;
    options.minimumSize = 1;
    options.maximumSize = maximumSize;
    options.acquireTimeout = std::chrono::milliseconds(2000);
    return options;
}

} // namespace

MYSQLW_TEST(Pool, handsOutWorkingConnectionsAndTakesThemBack) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionPool pool(testConfig(), smallPool(2));

    {
        PooledConnection connection = pool.acquire();
        MYSQLW_CHECK(connection.isValid());
        MYSQLW_CHECK_EQUAL(connection->query("SELECT 1").scalar<int64_t>(),
                           static_cast<int64_t>(1));

        const ConnectionPool::Stats busy = pool.stats();
        MYSQLW_CHECK_EQUAL(busy.inUse, static_cast<std::size_t>(1));
    }

    const ConnectionPool::Stats idle = pool.stats();
    MYSQLW_CHECK_EQUAL(idle.inUse, static_cast<std::size_t>(0));
    MYSQLW_CHECK_EQUAL(idle.idle, static_cast<std::size_t>(1));
    MYSQLW_CHECK_EQUAL(idle.acquiredTotal, static_cast<uint64_t>(1));
}

MYSQLW_TEST(Pool, reusesTheSameConnectionRatherThanOpeningMore) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionPool pool(testConfig(), smallPool(4));

    uint64_t firstId = 0;
    for (int attempt = 0; attempt < 5; ++attempt) {
        PooledConnection connection = pool.acquire();
        if (attempt == 0) {
            firstId = connection->connectionId();
        } else {
            MYSQLW_CHECK_EQUAL(connection->connectionId(), firstId);
        }
    }

    MYSQLW_CHECK_EQUAL(pool.stats().createdTotal, static_cast<uint64_t>(1));
}

MYSQLW_TEST(Pool, waitingPastTheTimeoutIsAPoolError) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionPool::Options options = smallPool(1);
    options.acquireTimeout = std::chrono::milliseconds(200);
    ConnectionPool pool(testConfig(), options);

    PooledConnection held = pool.acquire();

    const std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    try {
        pool.acquire();
        MYSQLW_CHECK(false);
    } catch (const PoolError& error) {
        MYSQLW_CHECK(error.category() == ErrorCategory::Pool);
        const std::chrono::milliseconds waited =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started);
        // It waited, rather than failing at once or hanging forever.
        MYSQLW_CHECK(waited.count() >= 150);
        MYSQLW_CHECK(waited.count() < 2000);
    }

    MYSQLW_CHECK_EQUAL(pool.stats().timeoutTotal, static_cast<uint64_t>(1));

    // Letting the connection go makes one available again.
    held.release();
    MYSQLW_CHECK_NOTHROW(pool.acquire());
}

MYSQLW_TEST(Pool, aConnectionComesBackWhenItsHolderBlocksAndThenReleases) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionPool pool(testConfig(), smallPool(1));

    PooledConnection held = pool.acquire();

    std::atomic<bool> acquired(false);
    std::thread waiter([&]() {
        try {
            PooledConnection second = pool.acquire(std::chrono::milliseconds(3000));
            acquired = second.isValid();
        } catch (...) {
        }
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    MYSQLW_CHECK(!acquired);
    held.release();

    waiter.join();
    MYSQLW_CHECK(acquired);
}

MYSQLW_TEST(Pool, aTransactionTheBorrowerLeftOpenIsRolledBackOnReturn) {
    MYSQLW_REQUIRE_DATABASE();

    Connection setup(testConfig());
    test::TestTable table(setup, "mysqlw_poolreset", "n INT NOT NULL");

    ConnectionPool pool(testConfig(), smallPool(1));

    // The transaction object deliberately outlives the borrowed connection,
    // which is what happens in real code when someone stores one somewhere it
    // does not belong.
    std::unique_ptr<Transaction> leaked;
    {
        PooledConnection connection = pool.acquire();
        leaked.reset(new Transaction(connection->begin()));
        connection->execute("INSERT INTO mysqlw_poolreset VALUES (1)");
        MYSQLW_CHECK_EQUAL(
            connection->query("SELECT COUNT(*) FROM mysqlw_poolreset").scalar<int64_t>(),
            static_cast<int64_t>(1));
    }  // Returned to the pool, which rolls the transaction back.

    MYSQLW_CHECK_EQUAL(setup.query("SELECT COUNT(*) FROM mysqlw_poolreset").scalar<int64_t>(),
                       static_cast<int64_t>(0));

    // And the next borrower gets a connection with no transaction open.
    {
        PooledConnection connection = pool.acquire();
        MYSQLW_CHECK(!connection->inTransaction());
        MYSQLW_CHECK_NOTHROW(connection->begin());
    }

    leaked.reset();
}

MYSQLW_TEST(Pool, replacesAConnectionTheServerHasKilled) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionPool::Options options = smallPool(1);
    options.validateOnAcquire = true;
    ConnectionPool pool(testConfig(), options);

    uint64_t firstId = 0;
    {
        PooledConnection connection = pool.acquire();
        firstId = connection->connectionId();
    }

    Connection assassin(testConfig());
    assassin.execute("KILL " + std::to_string(firstId));
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    {
        PooledConnection connection = pool.acquire();
        // A different session, opened to replace the dead one, and working.
        MYSQLW_CHECK(connection->connectionId() != firstId);
        MYSQLW_CHECK_EQUAL(connection->query("SELECT 1").scalar<int64_t>(),
                           static_cast<int64_t>(1));
    }

    MYSQLW_CHECK(pool.stats().discardedTotal >= 1);
}

MYSQLW_TEST(Pool, refusesWorkOnceClosed) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionPool pool(testConfig(), smallPool(2));
    PooledConnection held = pool.acquire();

    pool.close();

    MYSQLW_CHECK_THROWS_AS(pool.acquire(), PoolError);

    // A connection already handed out keeps working; it is simply not taken
    // back into the pool.
    MYSQLW_CHECK_EQUAL(held->query("SELECT 1").scalar<int64_t>(), static_cast<int64_t>(1));
    held.release();
    MYSQLW_CHECK_EQUAL(pool.stats().idle, static_cast<std::size_t>(0));
}

MYSQLW_TEST(Pool, aHandleMayOutliveThePoolObject) {
    MYSQLW_REQUIRE_DATABASE();

    PooledConnection connection;
    {
        ConnectionPool pool(testConfig(), smallPool(1));
        connection = pool.acquire();
    }  // The pool object is gone; its innards are kept alive by the handle.

    MYSQLW_CHECK_EQUAL(connection->query("SELECT 1").scalar<int64_t>(), static_cast<int64_t>(1));
    MYSQLW_CHECK_NOTHROW(connection.release());
}

MYSQLW_TEST(Pool, servesManyThreadsAtOnceWithoutLosingOrSharingConnections) {
    MYSQLW_REQUIRE_DATABASE();

    Connection setup(testConfig());
    test::TestTable table(setup, "mysqlw_poolstress",
                          "id INT AUTO_INCREMENT PRIMARY KEY, worker INT NOT NULL");

    ConnectionPool::Options options;
    options.minimumSize = 2;
    options.maximumSize = 4;
    options.acquireTimeout = std::chrono::milliseconds(10000);
    ConnectionPool pool(testConfig(), options);

    const int workerCount = 16;
    const int perWorker = 25;
    std::atomic<int> failures(0);
    std::atomic<int> usageErrors(0);

    std::vector<std::thread> workers;
    for (int worker = 0; worker < workerCount; ++worker) {
        workers.push_back(std::thread([&, worker]() {
            for (int index = 0; index < perWorker; ++index) {
                try {
                    PooledConnection connection = pool.acquire();
                    connection->execute("INSERT INTO mysqlw_poolstress (worker) VALUES (?)",
                                        worker);
                } catch (const UsageError&) {
                    // Would mean two threads were handed the same connection.
                    ++usageErrors;
                } catch (...) {
                    ++failures;
                }
            }
        }));
    }
    for (std::size_t index = 0; index < workers.size(); ++index) { workers[index].join(); }

    MYSQLW_CHECK_EQUAL(usageErrors.load(), 0);
    MYSQLW_CHECK_EQUAL(failures.load(), 0);
    MYSQLW_CHECK_EQUAL(setup.query("SELECT COUNT(*) FROM mysqlw_poolstress").scalar<int64_t>(),
                       static_cast<int64_t>(workerCount * perWorker));

    const ConnectionPool::Stats stats = pool.stats();
    MYSQLW_CHECK_EQUAL(stats.inUse, static_cast<std::size_t>(0));
    // Never more than the ceiling, however hard it was pushed.
    MYSQLW_CHECK(stats.open <= 4);
    MYSQLW_CHECK_EQUAL(stats.acquiredTotal, static_cast<uint64_t>(workerCount * perWorker));
}

MYSQLW_TEST(Pool, rejectsAnImpossibleConfiguration) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionPool::Options options;
    options.maximumSize = 0;
    MYSQLW_CHECK_THROWS_AS(ConnectionPool(testConfig(), options), UsageError);

    ConnectionPool::Options tooSmall;
    tooSmall.minimumSize = 5;
    tooSmall.maximumSize = 2;
    MYSQLW_CHECK_THROWS_AS(ConnectionPool(testConfig(), tooSmall), UsageError);
}

MYSQLW_TEST(Pool, aBadConfigurationFailsAtStartupRatherThanDuringTheFirstRequest) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionConfig config = testConfig();
    config.password("not the password");

    ConnectionPool::Options options = smallPool(2);
    options.minimumSize = 1;

    // minimumSize connections are opened by the constructor, so this is where
    // the problem surfaces.
    MYSQLW_CHECK_THROWS_AS(ConnectionPool(config, options), ConnectionError);
}
