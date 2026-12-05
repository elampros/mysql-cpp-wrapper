#include "IntegrationSupport.hpp"

#include <memory>

using namespace mysqlw;
using mysqlw::test::testConfig;

namespace {

int64_t countRows(Connection& connection, const std::string& table) {
    return connection.query("SELECT COUNT(*) FROM " + table).scalar<int64_t>();
}

} // namespace

MYSQLW_TEST(Transaction, commitKeepsTheWork) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_tx", "n INT NOT NULL");

    {
        Transaction transaction = connection.begin();
        MYSQLW_CHECK(transaction.isActive());
        MYSQLW_CHECK(connection.inTransaction());
        connection.execute("INSERT INTO mysqlw_tx VALUES (1)");
        transaction.commit();
        MYSQLW_CHECK(!transaction.isActive());
        MYSQLW_CHECK(!connection.inTransaction());
    }

    MYSQLW_CHECK_EQUAL(countRows(connection, "mysqlw_tx"), static_cast<int64_t>(1));
}

MYSQLW_TEST(Transaction, rollbackDiscardsIt) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_tx2", "n INT NOT NULL");

    {
        Transaction transaction = connection.begin();
        connection.execute("INSERT INTO mysqlw_tx2 VALUES (1)");
        MYSQLW_CHECK_EQUAL(countRows(connection, "mysqlw_tx2"), static_cast<int64_t>(1));
        transaction.rollback();
    }

    MYSQLW_CHECK_EQUAL(countRows(connection, "mysqlw_tx2"), static_cast<int64_t>(0));
}

MYSQLW_TEST(Transaction, aTransactionNobodyCommittedIsRolledBack) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_tx3", "n INT NOT NULL");

    {
        Transaction transaction = connection.begin();
        connection.execute("INSERT INTO mysqlw_tx3 VALUES (1)");
        // No commit, no rollback: the scope simply ends, as it would on an
        // early return or an exception.
    }

    MYSQLW_CHECK_EQUAL(countRows(connection, "mysqlw_tx3"), static_cast<int64_t>(0));
    MYSQLW_CHECK(!connection.inTransaction());
    // And the connection is fit for use afterwards.
    MYSQLW_CHECK_NOTHROW(connection.execute("INSERT INTO mysqlw_tx3 VALUES (2)"));
    MYSQLW_CHECK_EQUAL(countRows(connection, "mysqlw_tx3"), static_cast<int64_t>(1));
}

MYSQLW_TEST(Transaction, anExceptionOnTheWayOutRollsBack) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_tx4", "n INT NOT NULL");

    try {
        Transaction transaction = connection.begin();
        connection.execute("INSERT INTO mysqlw_tx4 VALUES (1)");
        throw std::runtime_error("something went wrong halfway through");
    } catch (const std::runtime_error&) {
        // Expected.
    }

    MYSQLW_CHECK_EQUAL(countRows(connection, "mysqlw_tx4"), static_cast<int64_t>(0));
}

MYSQLW_TEST(Transaction, nestingIsRefusedRatherThanFaked) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());

    Transaction outer = connection.begin();
    MYSQLW_CHECK_THROWS_AS(connection.begin(), TransactionError);
    outer.rollback();

    // And once it is over, a new one is fine.
    MYSQLW_CHECK_NOTHROW(connection.begin());
}

MYSQLW_TEST(Transaction, usingAFinishedTransactionIsAnError) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());

    Transaction transaction = connection.begin();
    transaction.commit();

    MYSQLW_CHECK_THROWS_AS(transaction.commit(), TransactionError);
    MYSQLW_CHECK_THROWS_AS(transaction.rollback(), TransactionError);
    MYSQLW_CHECK_THROWS_AS(transaction.savepoint("s"), TransactionError);
}

MYSQLW_TEST(Transaction, theIsolationLevelActuallyChangesWhatTheTransactionSees) {
    MYSQLW_REQUIRE_DATABASE();

    Connection reader(testConfig());
    Connection writer(testConfig());
    test::TestTable table(reader, "mysqlw_isolation", "n INT NOT NULL");

    // Reading a variable would only prove we sent a statement. What matters is
    // whether the transaction's view of the world behaves as the level says,
    // so that is what is checked.

    {
        // REPEATABLE READ: the snapshot is taken at the first read and does
        // not move, so a row committed by someone else stays invisible.
        Transaction transaction = reader.begin(IsolationLevel::RepeatableRead);
        MYSQLW_CHECK(transaction.isolationLevel() == IsolationLevel::RepeatableRead);
        MYSQLW_CHECK_EQUAL(countRows(reader, "mysqlw_isolation"), static_cast<int64_t>(0));

        writer.execute("INSERT INTO mysqlw_isolation VALUES (1)");

        MYSQLW_CHECK_EQUAL(countRows(reader, "mysqlw_isolation"), static_cast<int64_t>(0));
        transaction.commit();
    }

    // Outside the transaction it is there.
    MYSQLW_CHECK_EQUAL(countRows(reader, "mysqlw_isolation"), static_cast<int64_t>(1));

    {
        // READ COMMITTED: each statement sees whatever has been committed by
        // the time it runs.
        Transaction transaction = reader.begin(IsolationLevel::ReadCommitted);
        MYSQLW_CHECK_EQUAL(countRows(reader, "mysqlw_isolation"), static_cast<int64_t>(1));

        writer.execute("INSERT INTO mysqlw_isolation VALUES (2)");

        MYSQLW_CHECK_EQUAL(countRows(reader, "mysqlw_isolation"), static_cast<int64_t>(2));
        transaction.commit();
    }
}

MYSQLW_TEST(Transaction, theIsolationLevelIsNotLeftBehindForTheNextTransaction) {
    MYSQLW_REQUIRE_DATABASE();

    Connection reader(testConfig());
    Connection writer(testConfig());
    test::TestTable table(reader, "mysqlw_isolation2", "n INT NOT NULL");

    {
        Transaction transaction = reader.begin(IsolationLevel::ReadCommitted);
        transaction.commit();
    }

    // SET TRANSACTION applies to the next transaction only, so this one is
    // back to the session's own level, which is REPEATABLE READ by default.
    {
        Transaction transaction = reader.begin();
        MYSQLW_CHECK_EQUAL(countRows(reader, "mysqlw_isolation2"), static_cast<int64_t>(0));
        writer.execute("INSERT INTO mysqlw_isolation2 VALUES (1)");
        MYSQLW_CHECK_EQUAL(countRows(reader, "mysqlw_isolation2"), static_cast<int64_t>(0));
        transaction.commit();
    }
}

MYSQLW_TEST(Transaction, savepointsUndoPartOfTheWork) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_savepoint", "n INT NOT NULL");

    Transaction transaction = connection.begin();
    connection.execute("INSERT INTO mysqlw_savepoint VALUES (1)");

    {
        Savepoint savepoint = transaction.savepoint("step_two");
        MYSQLW_CHECK(savepoint.isActive());
        connection.execute("INSERT INTO mysqlw_savepoint VALUES (2)");
        MYSQLW_CHECK_EQUAL(countRows(connection, "mysqlw_savepoint"), static_cast<int64_t>(2));

        savepoint.rollbackTo();
        MYSQLW_CHECK_EQUAL(countRows(connection, "mysqlw_savepoint"), static_cast<int64_t>(1));
    }

    transaction.commit();
    MYSQLW_CHECK_EQUAL(countRows(connection, "mysqlw_savepoint"), static_cast<int64_t>(1));
}

MYSQLW_TEST(Transaction, aReleasedSavepointKeepsItsWork) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_savepoint2", "n INT NOT NULL");

    Transaction transaction = connection.begin();
    {
        Savepoint savepoint = transaction.savepoint("step");
        connection.execute("INSERT INTO mysqlw_savepoint2 VALUES (1)");
        savepoint.release();
        MYSQLW_CHECK(!savepoint.isActive());
        MYSQLW_CHECK_THROWS_AS(savepoint.rollbackTo(), TransactionError);
    }
    transaction.commit();

    MYSQLW_CHECK_EQUAL(countRows(connection, "mysqlw_savepoint2"), static_cast<int64_t>(1));
}

MYSQLW_TEST(Transaction, aSavepointNameIsCheckedBecauseItCannotBeAParameter) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());

    Transaction transaction = connection.begin();

    MYSQLW_CHECK_NOTHROW(transaction.savepoint("valid_name_$1"));
    MYSQLW_CHECK_THROWS_AS(transaction.savepoint(""), UsageError);
    MYSQLW_CHECK_THROWS_AS(transaction.savepoint("1leading_digit"), UsageError);
    MYSQLW_CHECK_THROWS_AS(transaction.savepoint("has space"), UsageError);
    MYSQLW_CHECK_THROWS_AS(transaction.savepoint("x`; DROP TABLE y; --"), UsageError);
    MYSQLW_CHECK_THROWS_AS(transaction.savepoint(std::string(65, 'a')), UsageError);

    transaction.rollback();
}

MYSQLW_TEST(Transaction, aDuplicateKeyIsAConstraintErrorWithItsDetails) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_unique",
                          "id INT PRIMARY KEY, label VARCHAR(20) NOT NULL UNIQUE");

    connection.execute("INSERT INTO mysqlw_unique VALUES (?, ?)", 1, std::string("one"));

    try {
        connection.execute("INSERT INTO mysqlw_unique VALUES (?, ?)", 1, std::string("again"));
        MYSQLW_CHECK(false);
    } catch (const ConstraintError& error) {
        MYSQLW_CHECK(error.category() == ErrorCategory::Constraint);
        MYSQLW_CHECK_EQUAL(error.nativeCode(), 1062u);
        MYSQLW_CHECK_EQUAL(error.sqlState(), std::string("23000"));
        // A constraint violation is a logic problem. Retrying cannot help.
        MYSQLW_CHECK(!error.isRetryable());
    }

    // A ConstraintError is a QueryError, so code that catches the broader type
    // keeps working.
    MYSQLW_CHECK_THROWS_AS(
        connection.execute("INSERT INTO mysqlw_unique VALUES (?, ?)", 2, std::string("one")),
        QueryError);
}

MYSQLW_TEST(Transaction, aNullInANotNullColumnIsAConstraintError) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_notnull", "label VARCHAR(20) NOT NULL");

    MYSQLW_CHECK_THROWS_AS(
        connection.execute("INSERT INTO mysqlw_notnull VALUES (?)", mysqlw::null),
        ConstraintError);
}

MYSQLW_TEST(Transaction, aForeignKeyViolationIsAConstraintError) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());

    connection.execute("DROP TABLE IF EXISTS mysqlw_child");
    connection.execute("DROP TABLE IF EXISTS mysqlw_parent");
    connection.execute("CREATE TABLE mysqlw_parent (id INT PRIMARY KEY) ENGINE=InnoDB");
    connection.execute("CREATE TABLE mysqlw_child ("
                       "id INT PRIMARY KEY,"
                       "parent_id INT NOT NULL,"
                       "FOREIGN KEY (parent_id) REFERENCES mysqlw_parent(id)"
                       ") ENGINE=InnoDB");

    try {
        connection.execute("INSERT INTO mysqlw_child VALUES (?, ?)", 1, 999);
        MYSQLW_CHECK(false);
    } catch (const ConstraintError& error) {
        MYSQLW_CHECK(error.category() == ErrorCategory::Constraint);
        MYSQLW_CHECK(!error.isRetryable());
    }

    connection.execute("INSERT INTO mysqlw_parent VALUES (1)");
    MYSQLW_CHECK_NOTHROW(connection.execute("INSERT INTO mysqlw_child VALUES (?, ?)", 1, 1));

    // The parent now has a child, so it cannot simply go away.
    MYSQLW_CHECK_THROWS_AS(connection.execute("DELETE FROM mysqlw_parent WHERE id = 1"),
                           ConstraintError);

    connection.execute("DROP TABLE mysqlw_child");
    connection.execute("DROP TABLE mysqlw_parent");
}
