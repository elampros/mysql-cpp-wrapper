// What using the library looks like. Not a test; it is built as part of the
// ordinary build so that it cannot quietly stop compiling.
//
// Note what is absent: no MYSQL*, no MYSQL_BIND, no escaping, no error numbers,
// no mysql.h on this file's include path even if it wanted one.
#include <iostream>

#include "mysqlw/mysqlw.hpp"

namespace {

void createSchema(mysqlw::Connection& connection) {
    connection.execute(
        "CREATE TABLE IF NOT EXISTS invoices ("
        "  id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
        "  customer VARCHAR(100) NOT NULL,"
        "  total DECIMAL(12,2) NOT NULL,"
        "  due_on DATE NOT NULL,"
        "  note TEXT NULL,"
        "  INDEX (customer)"
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
}

uint64_t addInvoice(mysqlw::Connection& connection,
                    const std::string& customer,
                    const mysqlw::Decimal& total,
                    const mysqlw::Date& dueOn) {
    // Parameters, never string building. The customer name can contain
    // anything at all - quotes, semicolons, a whole SQL injection attempt -
    // and it is still just a name.
    connection.execute("INSERT INTO invoices (customer, total, due_on) VALUES (?, ?, ?)",
                       customer, total, dueOn);
    return connection.lastInsertId();
}

void printInvoices(mysqlw::Connection& connection, const std::string& customer) {
    const mysqlw::ResultSet invoices = connection.query(
        "SELECT id, total, due_on, note FROM invoices WHERE customer = ? ORDER BY due_on",
        customer);

    std::cout << invoices.size() << " invoice(s) for " << customer << "\n";

    for (mysqlw::ResultSet::const_iterator row = invoices.begin(); row != invoices.end(); ++row) {
        // get<T> is exact or it throws: the DECIMAL stays a decimal, and the
        // nullable note comes back as something that can be absent.
        const uint64_t id = row->get<uint64_t>("id");
        const mysqlw::Decimal total = row->get<mysqlw::Decimal>("total");
        const mysqlw::Date dueOn = row->get<mysqlw::Date>("due_on");
        const mysqlw::Nullable<std::string> note = row->getOpt<std::string>("note");

        std::cout << "  #" << id << "  " << total.text() << "  due " << dueOn.toString() << "  "
                  << note.valueOr("(no note)") << "\n";
    }
}

void moveMoney(mysqlw::Connection& connection, uint64_t fromId, uint64_t toId,
               const mysqlw::Decimal& amount) {
    mysqlw::Transaction transaction = connection.begin();

    connection.execute("UPDATE invoices SET total = total - ? WHERE id = ?", amount, fromId);
    connection.execute("UPDATE invoices SET total = total + ? WHERE id = ?", amount, toId);

    transaction.commit();
    // Had anything above thrown, the transaction's destructor would have rolled
    // it back on the way out. There is no path that leaves half of this done.
}

} // namespace

int main() {
    // Diagnostics the library cannot report by throwing - a rollback that
    // failed inside a destructor - arrive here.
    mysqlw::setLogHandler([](const std::string& message) {
        std::cerr << "[mysqlw] " << message << "\n";
    });

    mysqlw::ConnectionConfig config;
    config.host("127.0.0.1")
        .port(3307)
        .user("mysqlw")
        .password("mysqlw")
        .database("mysqlw_test")
        .connectTimeout(std::chrono::seconds(5));

    try {
        mysqlw::Connection connection(config);
        std::cout << "connected to " << connection.serverVersion() << "\n";

        createSchema(connection);

        const uint64_t first = addInvoice(connection, "O'Brien & Sons",
                                          mysqlw::Decimal("1234.56"), mysqlw::Date(2026, 12, 31));
        const uint64_t second = addInvoice(connection, "O'Brien & Sons",
                                           mysqlw::Decimal("10.00"), mysqlw::Date(2027, 1, 15));

        moveMoney(connection, first, second, mysqlw::Decimal("4.56"));
        printInvoices(connection, "O'Brien & Sons");

        connection.execute("DROP TABLE invoices");
        return 0;
    } catch (const mysqlw::ConnectionError& error) {
        std::cerr << "could not talk to the database: " << error.what() << "\n";
        std::cerr << (error.isRetryable() ? "worth retrying" : "not worth retrying") << "\n";
        return 1;
    } catch (const mysqlw::Error& error) {
        std::cerr << "database error [" << mysqlw::toString(error.category())
                  << "]: " << error.message() << "\n";
        if (!error.context().empty()) { std::cerr << "  while: " << error.context() << "\n"; }
        return 1;
    }
}
