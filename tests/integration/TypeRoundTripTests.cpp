// The type matrix: every type the wrapper claims to support, written to a real
// server and read back, at the edges of its range.
//
// This is where a wrapper earns its keep. Silent truncation, a lost sign, a
// mangled multibyte character or a DECIMAL rounded through a double all look
// fine in a unit test and ruin a ledger in production.
#include "IntegrationSupport.hpp"

#include <limits>
#include <string>

using namespace mysqlw;
using mysqlw::test::testConfig;

// ---------------------------------------------------------------------------
// Integers
// ---------------------------------------------------------------------------

MYSQLW_TEST(RoundTrip, signedIntegersAtTheirLimits) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_signed",
                          "t TINYINT NOT NULL,"
                          "s SMALLINT NOT NULL,"
                          "m MEDIUMINT NOT NULL,"
                          "i INT NOT NULL,"
                          "b BIGINT NOT NULL");

    connection.execute("INSERT INTO mysqlw_signed VALUES (?, ?, ?, ?, ?)",
                       static_cast<int>(-128), static_cast<int>(-32768), -8388608,
                       std::numeric_limits<int32_t>::min(),
                       std::numeric_limits<int64_t>::min());
    connection.execute("INSERT INTO mysqlw_signed VALUES (?, ?, ?, ?, ?)",
                       static_cast<int>(127), static_cast<int>(32767), 8388607,
                       std::numeric_limits<int32_t>::max(),
                       std::numeric_limits<int64_t>::max());

    const ResultSet rows = connection.query("SELECT t, s, m, i, b FROM mysqlw_signed ORDER BY b");
    MYSQLW_REQUIRE_EQUAL(rows.size(), static_cast<std::size_t>(2));

    MYSQLW_CHECK_EQUAL(rows[0].get<signed char>("t"), static_cast<signed char>(-128));
    MYSQLW_CHECK_EQUAL(rows[0].get<short>("s"), static_cast<short>(-32768));
    MYSQLW_CHECK_EQUAL(rows[0].get<int>("m"), -8388608);
    MYSQLW_CHECK_EQUAL(rows[0].get<int32_t>("i"), std::numeric_limits<int32_t>::min());
    MYSQLW_CHECK_EQUAL(rows[0].get<int64_t>("b"), std::numeric_limits<int64_t>::min());

    MYSQLW_CHECK_EQUAL(rows[1].get<signed char>("t"), static_cast<signed char>(127));
    MYSQLW_CHECK_EQUAL(rows[1].get<short>("s"), static_cast<short>(32767));
    MYSQLW_CHECK_EQUAL(rows[1].get<int>("m"), 8388607);
    MYSQLW_CHECK_EQUAL(rows[1].get<int32_t>("i"), std::numeric_limits<int32_t>::max());
    MYSQLW_CHECK_EQUAL(rows[1].get<int64_t>("b"), std::numeric_limits<int64_t>::max());

    // A value that does not fit the requested type is refused, not wrapped.
    MYSQLW_CHECK_THROWS_AS(rows[1].get<signed char>("b"), OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(rows[0].get<unsigned int>("b"), OutOfRangeError);
}

MYSQLW_TEST(RoundTrip, unsignedIntegersAtTheirLimits) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_unsigned",
                          "t TINYINT UNSIGNED NOT NULL,"
                          "s SMALLINT UNSIGNED NOT NULL,"
                          "m MEDIUMINT UNSIGNED NOT NULL,"
                          "i INT UNSIGNED NOT NULL,"
                          "b BIGINT UNSIGNED NOT NULL");

    connection.execute("INSERT INTO mysqlw_unsigned VALUES (?, ?, ?, ?, ?)",
                       static_cast<unsigned>(255), static_cast<unsigned>(65535),
                       static_cast<unsigned>(16777215),
                       std::numeric_limits<uint32_t>::max(),
                       std::numeric_limits<uint64_t>::max());

    const Row& row = connection.query("SELECT t, s, m, i, b FROM mysqlw_unsigned").single();

    MYSQLW_CHECK_EQUAL(row.get<unsigned char>("t"), static_cast<unsigned char>(255));
    MYSQLW_CHECK_EQUAL(row.get<unsigned short>("s"), static_cast<unsigned short>(65535));
    MYSQLW_CHECK_EQUAL(row.get<uint32_t>("m"), static_cast<uint32_t>(16777215));
    MYSQLW_CHECK_EQUAL(row.get<uint32_t>("i"), std::numeric_limits<uint32_t>::max());
    MYSQLW_CHECK_EQUAL(row.get<uint64_t>("b"), std::numeric_limits<uint64_t>::max());

    // The wrapper knows these are unsigned, and says so.
    MYSQLW_CHECK(row.column("b").isUnsigned());
    MYSQLW_CHECK(row.at("b").type() == ValueType::UInt64);

    // 18446744073709551615 has no business being read as a signed integer.
    MYSQLW_CHECK_THROWS_AS(row.get<int64_t>("b"), OutOfRangeError);
}

// ---------------------------------------------------------------------------
// DECIMAL
// ---------------------------------------------------------------------------

MYSQLW_TEST(RoundTrip, decimalsSurviveExactly) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_decimal", "amount DECIMAL(30,10) NOT NULL");

    // A value no double can hold: 20 significant digits before the point and
    // 10 after. This is precisely why DECIMAL columns exist.
    const Decimal exact("12345678901234567890.1234567890");
    connection.execute("INSERT INTO mysqlw_decimal VALUES (?)", exact);

    const Row& row = connection.query("SELECT amount FROM mysqlw_decimal").single();
    MYSQLW_CHECK_EQUAL(row.get<Decimal>("amount").text(),
                       std::string("12345678901234567890.1234567890"));
    MYSQLW_CHECK(row.get<Decimal>("amount") == exact);

    // Reading it as a double has to be asked for in so many words.
    MYSQLW_CHECK_THROWS_AS(row.get<double>("amount"), TypeMismatchError);
    MYSQLW_CHECK(row.at("amount").type() == ValueType::Decimal);
}

MYSQLW_TEST(RoundTrip, decimalScaleIsPreservedAsTheServerSpellsIt) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_decimal2", "amount DECIMAL(10,2) NOT NULL");

    connection.execute("INSERT INTO mysqlw_decimal2 VALUES (?)", Decimal("1.5"));
    const Row& row = connection.query("SELECT amount FROM mysqlw_decimal2").single();

    // The server stores two decimal places, so that is what comes back.
    MYSQLW_CHECK_EQUAL(row.get<Decimal>("amount").text(), std::string("1.50"));
    // Numerically it is still the same number.
    MYSQLW_CHECK(row.get<Decimal>("amount") == Decimal("1.5"));
}

MYSQLW_TEST(RoundTrip, anIntegerBoundToADecimalColumnStaysExact) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_decimal3", "amount DECIMAL(20,0) NOT NULL");

    connection.execute("INSERT INTO mysqlw_decimal3 VALUES (?)",
                       std::numeric_limits<int64_t>::max());
    const Row& row = connection.query("SELECT amount FROM mysqlw_decimal3").single();
    MYSQLW_CHECK_EQUAL(row.get<Decimal>("amount").toInt64(), std::numeric_limits<int64_t>::max());
    MYSQLW_CHECK_EQUAL(row.get<int64_t>("amount"), std::numeric_limits<int64_t>::max());
}

// ---------------------------------------------------------------------------
// Floating point
// ---------------------------------------------------------------------------

MYSQLW_TEST(RoundTrip, floatsAndDoubles) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_float", "f FLOAT NOT NULL, d DOUBLE NOT NULL");

    connection.execute("INSERT INTO mysqlw_float VALUES (?, ?)", 1.5f, 0.1);

    const Row& row = connection.query("SELECT f, d FROM mysqlw_float").single();

    // 1.5 is exactly representable in both.
    MYSQLW_CHECK(row.get<float>("f") == 1.5f);
    MYSQLW_CHECK(row.get<double>("f") == 1.5);

    // 0.1 is not representable in a float, so asking for one is refused
    // rather than quietly rounded.
    MYSQLW_CHECK(row.get<double>("d") == 0.1);
    MYSQLW_CHECK_THROWS_AS(row.get<float>("d"), OutOfRangeError);
}

MYSQLW_TEST(RoundTrip, aFloatColumnRoundTripsThroughTheDoubleItIsFetchedAs) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_float2", "f FLOAT NOT NULL");

    // Stored as a float, so the server keeps float precision; fetched as a
    // double, which holds every float exactly; narrowed back without loss.
    connection.execute("INSERT INTO mysqlw_float2 VALUES (?)", 0.1f);
    const Row& row = connection.query("SELECT f FROM mysqlw_float2").single();
    MYSQLW_CHECK(row.get<float>("f") == 0.1f);
}

// ---------------------------------------------------------------------------
// Character data
// ---------------------------------------------------------------------------

MYSQLW_TEST(RoundTrip, textIncludingFourByteCharacters) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_text",
                          "c CHAR(10) NOT NULL,"
                          "v VARCHAR(255) NOT NULL,"
                          "t TEXT NOT NULL");

    // Greek, an emoji (four bytes in UTF-8, which is what utf8mb4 is for) and
    // a quote, which would break any wrapper that built SQL by concatenation.
    const std::string greek = "\xce\xba\xce\xb1\xce\xbb\xce\xac";          // καλά
    const std::string emoji = "\xf0\x9f\x8e\xaf";                          // dart
    const std::string quoted = "O'Brien \"the\" \\ b";

    connection.execute("INSERT INTO mysqlw_text VALUES (?, ?, ?)", greek, emoji + greek, quoted);

    const Row& row = connection.query("SELECT c, v, t FROM mysqlw_text").single();
    MYSQLW_CHECK_EQUAL(row.get<std::string>("c"), greek);
    MYSQLW_CHECK_EQUAL(row.get<std::string>("v"), emoji + greek);
    MYSQLW_CHECK_EQUAL(row.get<std::string>("t"), quoted);
    MYSQLW_CHECK(row.at("t").type() == ValueType::String);
    MYSQLW_CHECK(!row.column("t").isBinary());
}

MYSQLW_TEST(RoundTrip, anEmptyStringIsNotNull) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_empty", "v VARCHAR(10) NULL");

    connection.execute("INSERT INTO mysqlw_empty VALUES (?)", std::string());
    connection.execute("INSERT INTO mysqlw_empty VALUES (?)", mysqlw::null);

    const ResultSet rows = connection.query("SELECT v FROM mysqlw_empty ORDER BY v IS NULL");
    MYSQLW_REQUIRE_EQUAL(rows.size(), static_cast<std::size_t>(2));

    MYSQLW_CHECK(!rows[0].isNull("v"));
    MYSQLW_CHECK_EQUAL(rows[0].get<std::string>("v"), std::string());
    MYSQLW_CHECK(rows[1].isNull("v"));
}

MYSQLW_TEST(RoundTrip, aLongTextValue) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_long", "t MEDIUMTEXT NOT NULL");

    // A megabyte, which is far past any fixed buffer size, and the reason the
    // fetch reads variable length columns in two passes.
    std::string large;
    large.reserve(1024 * 1024);
    for (std::size_t index = 0; index < 1024 * 1024; ++index) {
        large.push_back(static_cast<char>('a' + (index % 26)));
    }

    connection.execute("INSERT INTO mysqlw_long VALUES (?)", large);

    const Row& row = connection.query("SELECT t FROM mysqlw_long").single();
    const std::string recovered = row.get<std::string>("t");
    MYSQLW_CHECK_EQUAL(recovered.size(), large.size());
    MYSQLW_CHECK(recovered == large);
}

// ---------------------------------------------------------------------------
// Byte data
// ---------------------------------------------------------------------------

MYSQLW_TEST(RoundTrip, binaryDataIncludingNulBytes) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_binary",
                          "v VARBINARY(32) NOT NULL, b BLOB NOT NULL");

    Blob::Bytes raw;
    for (int value = 0; value < 256; ++value) {
        raw.push_back(static_cast<unsigned char>(value));
    }
    const Blob allBytes(raw);
    const Blob withNuls = Blob::fromString(std::string("a\0b\0\0c", 6));

    connection.execute("INSERT INTO mysqlw_binary VALUES (?, ?)", withNuls, allBytes);

    const Row& row = connection.query("SELECT v, b FROM mysqlw_binary").single();

    MYSQLW_CHECK(row.get<Blob>("v") == withNuls);
    MYSQLW_CHECK_EQUAL(row.get<Blob>("v").size(), static_cast<std::size_t>(6));
    MYSQLW_CHECK(row.get<Blob>("b") == allBytes);
    MYSQLW_CHECK_EQUAL(row.get<Blob>("b").size(), static_cast<std::size_t>(256));

    // Byte data does not pass itself off as text.
    MYSQLW_CHECK(row.column("b").isBinary());
    MYSQLW_CHECK(row.at("b").type() == ValueType::Blob);
    MYSQLW_CHECK_THROWS_AS(row.get<std::string>("b"), TypeMismatchError);
}

// ---------------------------------------------------------------------------
// Temporal types
// ---------------------------------------------------------------------------

MYSQLW_TEST(RoundTrip, datesTimesAndTimestamps) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_temporal",
                          "d DATE NOT NULL,"
                          "t TIME NOT NULL,"
                          "dt DATETIME NOT NULL,"
                          "ts TIMESTAMP NOT NULL");

    const Date date(2026, 12, 5);
    const Time time(12, 34, 56);
    const DateTime dateTime(2026, 12, 5, 20, 15, 1);
    const DateTime timestamp(2026, 6, 1, 10, 0, 0);

    connection.execute("INSERT INTO mysqlw_temporal VALUES (?, ?, ?, ?)",
                       date, time, dateTime, timestamp);

    const Row& row = connection.query("SELECT d, t, dt, ts FROM mysqlw_temporal").single();
    MYSQLW_CHECK(row.get<Date>("d") == date);
    MYSQLW_CHECK(row.get<Time>("t") == time);
    MYSQLW_CHECK(row.get<DateTime>("dt") == dateTime);
    MYSQLW_CHECK(row.get<DateTime>("ts") == timestamp);

    MYSQLW_CHECK(row.column("d").type() == ColumnType::Date);
    MYSQLW_CHECK(row.column("ts").type() == ColumnType::Timestamp);

    // A DATE is not a DATETIME, and the wrapper will not pretend otherwise.
    MYSQLW_CHECK_THROWS_AS(row.get<DateTime>("d"), TypeMismatchError);
}

MYSQLW_TEST(RoundTrip, theFullSignedTimeRange) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_time", "t TIME NOT NULL");

    // TIME is a signed duration in MySQL, not a clock reading.
    const Time lowest(838, 59, 59, 0, true);
    const Time highest(838, 59, 59);

    connection.execute("INSERT INTO mysqlw_time VALUES (?)", lowest);
    connection.execute("INSERT INTO mysqlw_time VALUES (?)", highest);
    connection.execute("INSERT INTO mysqlw_time VALUES (?)", Time(0, 0, 0));

    const ResultSet rows = connection.query("SELECT t FROM mysqlw_time ORDER BY t");
    MYSQLW_REQUIRE_EQUAL(rows.size(), static_cast<std::size_t>(3));

    MYSQLW_CHECK(rows[0].get<Time>(0) == lowest);
    MYSQLW_CHECK(rows[0].get<Time>(0).isNegative());
    MYSQLW_CHECK_EQUAL(rows[0].get<Time>(0).toString(), std::string("-838:59:59"));
    MYSQLW_CHECK(rows[1].get<Time>(0) == Time(0, 0, 0));
    MYSQLW_CHECK(rows[2].get<Time>(0) == highest);
    MYSQLW_CHECK_EQUAL(rows[2].get<Time>(0).hour(), 838);
}

MYSQLW_TEST(RoundTrip, microseconds) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    // MariaDB gained fractional seconds in 5.3; MySQL in 5.6.
    MYSQLW_REQUIRE_SERVER(connection, 50300, "fractional seconds");

    test::TestTable table(connection, "mysqlw_micro",
                          "dt DATETIME(6) NOT NULL, t TIME(6) NOT NULL");

    const DateTime dateTime(2026, 12, 5, 20, 15, 1, 123456);
    const Time time(1, 2, 3, 654321);

    connection.execute("INSERT INTO mysqlw_micro VALUES (?, ?)", dateTime, time);

    const Row& row = connection.query("SELECT dt, t FROM mysqlw_micro").single();
    MYSQLW_CHECK(row.get<DateTime>("dt") == dateTime);
    MYSQLW_CHECK_EQUAL(row.get<DateTime>("dt").microsecond(), static_cast<uint32_t>(123456));
    MYSQLW_CHECK(row.get<Time>("t") == time);
    MYSQLW_CHECK_EQUAL(row.get<Time>("t").microsecond(), static_cast<uint32_t>(654321));
}

MYSQLW_TEST(RoundTrip, theZeroDateIsRepresentable) {
    MYSQLW_REQUIRE_DATABASE();

    // The wrapper's default sql_mode is strict but does not include
    // NO_ZERO_DATE, so a server configured the old way can still store these,
    // and we have to be able to read what it stored.
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_zero", "d DATE NOT NULL, dt DATETIME NOT NULL");

    connection.execute("INSERT INTO mysqlw_zero VALUES (?, ?)", Date(), DateTime());

    const Row& row = connection.query("SELECT d, dt FROM mysqlw_zero").single();
    MYSQLW_CHECK(row.get<Date>("d").isZero());
    MYSQLW_CHECK(row.get<DateTime>("dt").isZero());
    MYSQLW_CHECK(!row.get<Date>("d").isValidCalendarDate());
    MYSQLW_CHECK_EQUAL(row.get<Date>("d").toString(), std::string("0000-00-00"));
    // And it is emphatically not NULL.
    MYSQLW_CHECK(!row.isNull("d"));
}

// ---------------------------------------------------------------------------
// The remaining types
// ---------------------------------------------------------------------------

MYSQLW_TEST(RoundTrip, yearEnumSetAndBit) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_misc",
                          "y YEAR NOT NULL,"
                          "e ENUM('small','medium','large') NOT NULL,"
                          "s SET('read','write','admin') NOT NULL,"
                          "b BIT(8) NOT NULL");

    connection.execute("INSERT INTO mysqlw_misc VALUES (?, ?, ?, b'10000001')",
                       2026, std::string("medium"), std::string("read,admin"));

    const Row& row = connection.query("SELECT y, e, s, b FROM mysqlw_misc").single();

    MYSQLW_CHECK(row.column("y").type() == ColumnType::Year);
    MYSQLW_CHECK_EQUAL(row.get<int>("y"), 2026);

    MYSQLW_CHECK(row.column("e").type() == ColumnType::Enum);
    MYSQLW_CHECK_EQUAL(row.get<std::string>("e"), std::string("medium"));

    MYSQLW_CHECK(row.column("s").type() == ColumnType::Set);
    MYSQLW_CHECK_EQUAL(row.get<std::string>("s"), std::string("read,admin"));

    // BIT is bytes on the wire, and is offered as such with a way to read it
    // as a number.
    MYSQLW_CHECK(row.column("b").type() == ColumnType::Bit);
    MYSQLW_CHECK_EQUAL(row.get<Blob>("b").toUInt64(), static_cast<uint64_t>(0x81));
}

MYSQLW_TEST(RoundTrip, nullInEveryKindOfColumn) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_nulls",
                          "i INT NULL,"
                          "u BIGINT UNSIGNED NULL,"
                          "d DECIMAL(10,2) NULL,"
                          "f DOUBLE NULL,"
                          "v VARCHAR(10) NULL,"
                          "b BLOB NULL,"
                          "dt DATETIME NULL,"
                          "da DATE NULL,"
                          "t TIME NULL");

    connection.execute("INSERT INTO mysqlw_nulls VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
                       mysqlw::null, mysqlw::null, mysqlw::null, mysqlw::null, mysqlw::null,
                       mysqlw::null, mysqlw::null, mysqlw::null, mysqlw::null);

    const Row& row =
        connection.query("SELECT i, u, d, f, v, b, dt, da, t FROM mysqlw_nulls").single();

    for (std::size_t index = 0; index < row.size(); ++index) {
        MYSQLW_CHECK(row.isNull(index));
        MYSQLW_CHECK(row.at(index).type() == ValueType::Null);
    }

    // A NULL read as a value throws, and read as an optional does not.
    MYSQLW_CHECK_THROWS_AS(row.get<int>("i"), NullValueError);
    MYSQLW_CHECK_THROWS_AS(row.get<std::string>("v"), NullValueError);
    MYSQLW_CHECK_THROWS_AS(row.get<Decimal>("d"), NullValueError);
    MYSQLW_CHECK_THROWS_AS(row.get<DateTime>("dt"), NullValueError);

    MYSQLW_CHECK(row.getOpt<int>("i").isNull());
    MYSQLW_CHECK(row.getOpt<std::string>("v").isNull());
    MYSQLW_CHECK(row.getOpt<Blob>("b").isNull());
    MYSQLW_CHECK_EQUAL(row.getOpt<int>("i").valueOr(-1), -1);
}

MYSQLW_TEST(RoundTrip, nullableColumnsWithAndWithoutValues) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_optional", "label VARCHAR(20) NULL, n INT NULL");

    connection.execute("INSERT INTO mysqlw_optional VALUES (?, ?)",
                       Nullable<std::string>(std::string("present")), Nullable<int>(7));
    connection.execute("INSERT INTO mysqlw_optional VALUES (?, ?)",
                       Nullable<std::string>(), Nullable<int>());

    const ResultSet rows =
        connection.query("SELECT label, n FROM mysqlw_optional ORDER BY label IS NULL");
    MYSQLW_REQUIRE_EQUAL(rows.size(), static_cast<std::size_t>(2));

    MYSQLW_CHECK_EQUAL(rows[0].getOpt<std::string>("label").value(), std::string("present"));
    MYSQLW_CHECK_EQUAL(rows[0].getOpt<int>("n").value(), 7);
    MYSQLW_CHECK(rows[1].getOpt<std::string>("label").isNull());
    MYSQLW_CHECK(rows[1].getOpt<int>("n").isNull());
}

MYSQLW_TEST(RoundTrip, booleanLikeColumns) {
    MYSQLW_REQUIRE_DATABASE();
    Connection connection(testConfig());
    test::TestTable table(connection, "mysqlw_bool", "flag TINYINT(1) NOT NULL");

    connection.execute("INSERT INTO mysqlw_bool VALUES (?)", true);
    connection.execute("INSERT INTO mysqlw_bool VALUES (?)", false);
    connection.execute("INSERT INTO mysqlw_bool VALUES (?)", 2);

    const ResultSet rows = connection.query("SELECT flag FROM mysqlw_bool ORDER BY flag");
    MYSQLW_REQUIRE_EQUAL(rows.size(), static_cast<std::size_t>(3));

    MYSQLW_CHECK_EQUAL(rows[0].get<bool>(0), false);
    MYSQLW_CHECK_EQUAL(rows[1].get<bool>(0), true);
    // TINYINT(1) is not a boolean type, it is a one-digit integer, and 2 is a
    // perfectly legal value in it. Reading that as a bool is refused.
    MYSQLW_CHECK_THROWS_AS(rows[2].get<bool>(0), OutOfRangeError);
    MYSQLW_CHECK_EQUAL(rows[2].get<int>(0), 2);
}
