#include "IntegrationSupport.hpp"

#include <string>

using namespace mysqlw;
using mysqlw::test::testConfig;

MYSQLW_TEST(Statement, insertReportsAffectedRowsAndTheGeneratedId) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_stmt",
                          "id INT AUTO_INCREMENT PRIMARY KEY, label VARCHAR(20) NOT NULL");

    const uint64_t affected =
        connection.execute("INSERT INTO mysqlw_stmt (label) VALUES (?)", std::string("first"));
    MYSQLW_CHECK_EQUAL(affected, static_cast<uint64_t>(1));
    MYSQLW_CHECK(connection.lastInsertId() > 0);

    const uint64_t firstId = connection.lastInsertId();
    connection.execute("INSERT INTO mysqlw_stmt (label) VALUES (?)", std::string("second"));
    MYSQLW_CHECK_EQUAL(connection.lastInsertId(), firstId + 1);

    const uint64_t updated =
        connection.execute("UPDATE mysqlw_stmt SET label = ? WHERE id = ?",
                           std::string("changed"), firstId);
    MYSQLW_CHECK_EQUAL(updated, static_cast<uint64_t>(1));

    // The default is changed rows, not matched rows, so writing the same value
    // again affects nothing.
    const uint64_t unchanged =
        connection.execute("UPDATE mysqlw_stmt SET label = ? WHERE id = ?",
                           std::string("changed"), firstId);
    MYSQLW_CHECK_EQUAL(unchanged, static_cast<uint64_t>(0));
}

MYSQLW_TEST(Statement, reportFoundRowsCountsMatchesInstead) {
    MYSQLW_REQUIRE_DATABASE();

    ConnectionConfig config = testConfig();
    config.reportFoundRows(true);

    Connection connection(config);
    test::TestTable table(connection, "mysqlw_found", "id INT PRIMARY KEY, label VARCHAR(20)");
    connection.execute("INSERT INTO mysqlw_found VALUES (?, ?)", 1, std::string("x"));

    const uint64_t matched = connection.execute("UPDATE mysqlw_found SET label = ? WHERE id = ?",
                                                std::string("x"), 1);
    MYSQLW_CHECK_EQUAL(matched, static_cast<uint64_t>(1));
}

MYSQLW_TEST(Statement, aPreparedStatementIsReusedWithDifferentParameters) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_reuse", "n INT NOT NULL, label VARCHAR(20) NOT NULL");

    Statement insert = connection.prepare("INSERT INTO mysqlw_reuse VALUES (?, ?)");
    MYSQLW_CHECK_EQUAL(insert.parameterCount(), static_cast<std::size_t>(2));

    for (int index = 0; index < 100; ++index) {
        insert.execute(index, "row " + std::to_string(index));
    }

    MYSQLW_CHECK_EQUAL(connection.query("SELECT COUNT(*) FROM mysqlw_reuse").scalar<int64_t>(),
                       static_cast<int64_t>(100));

    Statement select = connection.prepare("SELECT label FROM mysqlw_reuse WHERE n = ?");
    MYSQLW_CHECK_EQUAL(select.query(42).scalar<std::string>(), std::string("row 42"));
    MYSQLW_CHECK_EQUAL(select.query(7).scalar<std::string>(), std::string("row 7"));
}

MYSQLW_TEST(Statement, theWrongNumberOfArgumentsIsCaughtAtTheCallSite) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());

    Statement statement = connection.prepare("SELECT ? + ?");
    MYSQLW_CHECK_THROWS_AS(statement.query(1), UsageError);
    MYSQLW_CHECK_THROWS_AS(statement.query(1, 2, 3), UsageError);
    MYSQLW_CHECK_NOTHROW(statement.query(1, 2));
}

MYSQLW_TEST(Statement, anUnboundParameterIsAMistakeNotAnImplicitNull) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());

    Statement statement = connection.prepare("SELECT ? + ?");
    statement.bind(0, 1);
    MYSQLW_CHECK_THROWS_AS(statement.query(), UsageError);

    statement.bind(1, mysqlw::null);
    MYSQLW_CHECK_NOTHROW(statement.query());
}

MYSQLW_TEST(Statement, bindingPastTheLastPlaceholderIsRefused) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());

    Statement statement = connection.prepare("SELECT ?");
    MYSQLW_CHECK_THROWS_AS(statement.bind(1, 5), OutOfRangeError);
}

MYSQLW_TEST(Statement, queryAndExecuteRefuseEachOthersStatements) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_mixup", "n INT NOT NULL");

    // A SELECT run through execute() is almost always a mistake.
    MYSQLW_CHECK_THROWS_AS(connection.execute("SELECT 1"), UsageError);

    // And so is an INSERT run through query().
    MYSQLW_CHECK_THROWS_AS(connection.query("INSERT INTO mysqlw_mixup VALUES (1)"), UsageError);

    // Neither leaves the connection out of step with the server.
    MYSQLW_CHECK_EQUAL(connection.query("SELECT 1").scalar<int64_t>(), static_cast<int64_t>(1));
    MYSQLW_CHECK_EQUAL(connection.query("SELECT COUNT(*) FROM mysqlw_mixup").scalar<int64_t>(),
                       static_cast<int64_t>(0));
}

MYSQLW_TEST(Statement, badSqlIsAQueryError) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());

    try {
        connection.query("SELECT * FROM a_table_that_does_not_exist");
        MYSQLW_CHECK(false);
    } catch (const QueryError& error) {
        MYSQLW_CHECK(error.category() == ErrorCategory::Query);
        MYSQLW_CHECK(error.nativeCode() != 0);
        MYSQLW_CHECK(!error.isRetryable());
        // The SQL that failed is part of the message, which is the first thing
        // anybody reading a log wants to know.
        MYSQLW_CHECK(std::string(error.what()).find("a_table_that_does_not_exist") !=
                     std::string::npos);
    }

    MYSQLW_CHECK_THROWS_AS(connection.prepare("SELECT FROM WHERE"), QueryError);
    // The connection is still perfectly usable afterwards.
    MYSQLW_CHECK_EQUAL(connection.query("SELECT 1").scalar<int64_t>(), static_cast<int64_t>(1));
}

MYSQLW_TEST(Statement, parametersAreNeverInterpretedAsSql) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_injection", "label VARCHAR(100) NOT NULL");

    // The classic. It is stored as text, because that is all it can ever be.
    const std::string attack = "'); DROP TABLE mysqlw_injection; --";
    connection.execute("INSERT INTO mysqlw_injection VALUES (?)", attack);

    const Row& row = connection.query("SELECT label FROM mysqlw_injection").single();
    MYSQLW_CHECK_EQUAL(row.get<std::string>("label"), attack);
    MYSQLW_CHECK_EQUAL(connection.query("SELECT COUNT(*) FROM mysqlw_injection").scalar<int64_t>(),
                       static_cast<int64_t>(1));
}

MYSQLW_TEST(Statement, columnMetadataDescribesWhatWasSelected) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_meta",
                          "id INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
                          "total DECIMAL(10,2) NOT NULL,"
                          "note VARCHAR(50) NULL");
    connection.execute("INSERT INTO mysqlw_meta (total) VALUES (?)", Decimal("1.00"));

    const ResultSet rows =
        connection.query("SELECT id, total AS sum_due, note FROM mysqlw_meta");

    MYSQLW_REQUIRE_EQUAL(rows.columnCount(), static_cast<std::size_t>(3));

    MYSQLW_CHECK_EQUAL(rows.column(0).name(), std::string("id"));
    MYSQLW_CHECK(rows.column(0).type() == ColumnType::Int);
    MYSQLW_CHECK(rows.column(0).isUnsigned());
    MYSQLW_CHECK(!rows.column(0).isNullable());
    MYSQLW_CHECK(rows.column(0).isPrimaryKey());
    MYSQLW_CHECK(rows.column(0).isAutoIncrement());

    // The alias is the name you look it up by; the column keeps its own name.
    MYSQLW_CHECK_EQUAL(rows.column(1).name(), std::string("sum_due"));
    MYSQLW_CHECK_EQUAL(rows.column(1).originalName(), std::string("total"));
    MYSQLW_CHECK(rows.column(1).type() == ColumnType::Decimal);
    MYSQLW_CHECK_EQUAL(rows.column(1).decimals(), 2u);

    MYSQLW_CHECK(rows.column(2).isNullable());
    MYSQLW_CHECK(rows.hasColumn("sum_due"));
    MYSQLW_CHECK(!rows.hasColumn("total"));
    MYSQLW_CHECK_THROWS_AS(rows.column("total"), OutOfRangeError);
}

MYSQLW_TEST(Statement, anAmbiguousColumnNameIsReportedRatherThanGuessed) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable left(connection, "mysqlw_left", "id INT PRIMARY KEY, label VARCHAR(10)");
    test::TestTable right(connection, "mysqlw_right", "id INT PRIMARY KEY, label VARCHAR(10)");

    connection.execute("INSERT INTO mysqlw_left VALUES (1, 'left')");
    connection.execute("INSERT INTO mysqlw_right VALUES (1, 'right')");

    const ResultSet rows = connection.query(
        "SELECT l.id, l.label, r.label FROM mysqlw_left l JOIN mysqlw_right r ON l.id = r.id");

    const Row& row = rows.single();

    // Two columns are called "label". Reading by that name would be a coin
    // toss, so it is an error instead.
    MYSQLW_CHECK_THROWS_AS(row.at("label"), OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(row.get<std::string>("label"), OutOfRangeError);
    MYSQLW_CHECK(!row.hasColumn("label"));

    // By position both are available.
    MYSQLW_CHECK_EQUAL(row.get<std::string>(1), std::string("left"));
    MYSQLW_CHECK_EQUAL(row.get<std::string>(2), std::string("right"));
}

MYSQLW_TEST(Statement, errorsNameTheColumnTheyCameFrom) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_context", "amount DECIMAL(10,2) NULL");
    connection.execute("INSERT INTO mysqlw_context VALUES (NULL)");

    const Row& row = connection.query("SELECT amount FROM mysqlw_context").single();
    try {
        row.get<int>("amount");
        MYSQLW_CHECK(false);
    } catch (const NullValueError& error) {
        MYSQLW_CHECK(error.context().find("amount") != std::string::npos);
        MYSQLW_CHECK(error.context().find("DECIMAL") != std::string::npos);
    }
}

MYSQLW_TEST(Statement, unknownColumnsAndRowsAreReportedWithWhatIsAvailable) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());

    const ResultSet rows = connection.query("SELECT 1 AS one, 2 AS two");
    const Row& row = rows.single();

    try {
        row.at("three");
        MYSQLW_CHECK(false);
    } catch (const OutOfRangeError& error) {
        // The message lists the columns that do exist.
        const std::string text = error.what();
        MYSQLW_CHECK(text.find("one") != std::string::npos);
        MYSQLW_CHECK(text.find("two") != std::string::npos);
    }

    MYSQLW_CHECK_THROWS_AS(row.at(static_cast<std::size_t>(5)), OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(rows.at(1), OutOfRangeError);
}

MYSQLW_TEST(Statement, singleAndSingleOrNoneHoldTheirPromises) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_single", "n INT NOT NULL");

    MYSQLW_CHECK_THROWS_AS(connection.query("SELECT n FROM mysqlw_single").single(),
                           OutOfRangeError);
    MYSQLW_CHECK(connection.query("SELECT n FROM mysqlw_single").singleOrNone().isNull());

    connection.execute("INSERT INTO mysqlw_single VALUES (1)");
    MYSQLW_CHECK_EQUAL(connection.query("SELECT n FROM mysqlw_single").single().get<int>(0), 1);
    MYSQLW_CHECK_EQUAL(
        connection.query("SELECT n FROM mysqlw_single").singleOrNone().value().get<int>(0), 1);

    connection.execute("INSERT INTO mysqlw_single VALUES (2)");
    MYSQLW_CHECK_THROWS_AS(connection.query("SELECT n FROM mysqlw_single").single(),
                           OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(connection.query("SELECT n FROM mysqlw_single").singleOrNone(),
                           OutOfRangeError);
}

MYSQLW_TEST(Statement, rowsOutliveTheStatementTheyCameFrom) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_outlive", "label VARCHAR(20) NOT NULL");
    connection.execute("INSERT INTO mysqlw_outlive VALUES (?)", std::string("kept"));

    ResultSet rows;
    {
        Statement statement = connection.prepare("SELECT label FROM mysqlw_outlive");
        rows = statement.query();
    }  // The statement is gone, with its native handle and buffers.

    MYSQLW_CHECK_EQUAL(rows.single().get<std::string>("label"), std::string("kept"));
    MYSQLW_CHECK_EQUAL(rows.column(0).name(), std::string("label"));
}

MYSQLW_TEST(Statement, manyRowsComeBackInOrder) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_many", "n INT NOT NULL");

    Statement insert = connection.prepare("INSERT INTO mysqlw_many VALUES (?)");
    for (int index = 0; index < 1000; ++index) { insert.execute(index); }

    const ResultSet rows = connection.query("SELECT n FROM mysqlw_many ORDER BY n");
    MYSQLW_REQUIRE_EQUAL(rows.size(), static_cast<std::size_t>(1000));

    int expected = 0;
    for (ResultSet::const_iterator row = rows.begin(); row != rows.end(); ++row) {
        if (row->get<int>(0) != expected) {
            MYSQLW_CHECK_EQUAL(row->get<int>(0), expected);
            break;
        }
        ++expected;
    }
    MYSQLW_CHECK_EQUAL(expected, 1000);
}
