// The shape a service uses: one pool, owned centrally, reached through the
// application object; each unit of work borrows a connection and gives it back.
//
// It also shows the one piece of plumbing every service needs and that no
// wrapper can do for it: retrying a transaction that the server rolled back.
// A deadlock is not an error in the code, it is the database telling you to
// try again, which is why Error::isRetryable() exists.
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "mysqlw/mysqlw.hpp"

namespace {

/// The application object. Holds the pool for the life of the process.
class Application {
public:
    explicit Application(const mysqlw::ConnectionConfig& config)
        : pool_(config, makeOptions()) {}

    mysqlw::ConnectionPool& database() { return pool_; }

private:
    static mysqlw::ConnectionPool::Options makeOptions() {
        mysqlw::ConnectionPool::Options options;
        options.minimumSize = 2;   // opened at startup, so a bad config fails there
        options.maximumSize = 16;
        options.acquireTimeout = std::chrono::milliseconds(2000);
        return options;
    }

    mysqlw::ConnectionPool pool_;
};

/// Runs `work` inside a transaction, replaying it when the server rolls it
/// back for a reason that is worth retrying: a deadlock or a lock timeout.
/// Each attempt gets its own connection, because a lost connection is also a
/// retryable failure.
template <typename Work>
void inTransaction(mysqlw::ConnectionPool& pool, Work work, int attempts = 3) {
    for (int attempt = 1;; ++attempt) {
        try {
            mysqlw::PooledConnection connection = pool.acquire();
            mysqlw::Transaction transaction = connection->begin();
            work(*connection);
            transaction.commit();
            return;
        } catch (const mysqlw::Error& error) {
            if (!error.isRetryable() || attempt >= attempts) { throw; }
            std::cerr << "attempt " << attempt << " failed and will be retried: "
                      << error.message() << "\n";
            std::this_thread::sleep_for(std::chrono::milliseconds(10 * attempt));
        }
    }
}

void recordPayment(mysqlw::Connection& connection, int accountId, const mysqlw::Decimal& amount) {
    const mysqlw::Decimal balance =
        connection.query("SELECT balance FROM accounts WHERE id = ? FOR UPDATE", accountId)
            .scalar<mysqlw::Decimal>();

    std::cout << "account " << accountId << " was " << balance.text() << "\n";

    connection.execute("UPDATE accounts SET balance = balance + ? WHERE id = ?", amount, accountId);
    connection.execute("INSERT INTO payments (account_id, amount) VALUES (?, ?)", accountId,
                       amount);
}

} // namespace

int main() {
    mysqlw::setLogHandler([](const std::string& message) {
        std::cerr << "[mysqlw] " << message << "\n";
    });

    mysqlw::ConnectionConfig config;
    config.host("127.0.0.1").port(3307).user("mysqlw").password("mysqlw").database("mysqlw_test");

    try {
        Application application(config);

        {
            mysqlw::PooledConnection setup = application.database().acquire();
            setup->execute("CREATE TABLE IF NOT EXISTS accounts ("
                           "id INT PRIMARY KEY, balance DECIMAL(12,2) NOT NULL"
                           ") ENGINE=InnoDB");
            setup->execute("CREATE TABLE IF NOT EXISTS payments ("
                           "id BIGINT AUTO_INCREMENT PRIMARY KEY,"
                           "account_id INT NOT NULL,"
                           "amount DECIMAL(12,2) NOT NULL"
                           ") ENGINE=InnoDB");
            setup->execute("REPLACE INTO accounts VALUES (1, ?)", mysqlw::Decimal("100.00"));
        }

        // Several threads, one pool. Each borrows a connection, uses it alone,
        // and hands it back; the pool rolls back anything left open.
        std::vector<std::thread> workers;
        for (int worker = 0; worker < 4; ++worker) {
            workers.push_back(std::thread([&application]() {
                try {
                    inTransaction(application.database(), [](mysqlw::Connection& connection) {
                        recordPayment(connection, 1, mysqlw::Decimal("1.50"));
                    });
                } catch (const mysqlw::Error& error) {
                    std::cerr << "gave up: " << error.what() << "\n";
                }
            }));
        }
        for (std::size_t index = 0; index < workers.size(); ++index) { workers[index].join(); }

        mysqlw::PooledConnection connection = application.database().acquire();
        std::cout << "final balance: "
                  << connection->query("SELECT balance FROM accounts WHERE id = 1")
                         .scalar<mysqlw::Decimal>()
                         .text()
                  << "\n";
        std::cout << "payments recorded: "
                  << connection->query("SELECT COUNT(*) FROM payments").scalar<int64_t>() << "\n";

        const mysqlw::ConnectionPool::Stats stats = application.database().stats();
        std::cout << "pool: " << stats.open << " open, " << stats.createdTotal << " created, "
                  << stats.acquiredTotal << " acquired, " << stats.timeoutTotal << " timeouts\n";

        connection->execute("DROP TABLE payments");
        connection->execute("DROP TABLE accounts");
        return 0;
    } catch (const mysqlw::Error& error) {
        std::cerr << "database error: " << error.what() << "\n";
        return 1;
    }
}
