#include "Test.hpp"

#include "mysqlw/Types.hpp"

#include <string>

using mysqlw::Blob;
using mysqlw::Date;
using mysqlw::DateTime;
using mysqlw::Decimal;
using mysqlw::Time;

// ---------------------------------------------------------------------------
// Blob
// ---------------------------------------------------------------------------

MYSQLW_TEST(Blob, defaultIsEmpty) {
    Blob blob;
    MYSQLW_CHECK(blob.empty());
    MYSQLW_CHECK_EQUAL(blob.size(), static_cast<std::size_t>(0));
    MYSQLW_CHECK(blob.data() == NULL);
    MYSQLW_CHECK_EQUAL(blob.toString(), std::string());
}

MYSQLW_TEST(Blob, keepsEmbeddedNulBytes) {
    const char raw[] = {'a', '\0', 'b', '\0', '\0', 'c'};
    Blob blob(raw, sizeof(raw));
    MYSQLW_CHECK_EQUAL(blob.size(), sizeof(raw));
    const std::string recovered = blob.toString();
    MYSQLW_CHECK_EQUAL(recovered.size(), sizeof(raw));
    MYSQLW_CHECK(recovered == std::string(raw, sizeof(raw)));
}

MYSQLW_TEST(Blob, fromStringCopiesEveryByte) {
    std::string text("x\0y", 3);
    Blob blob = Blob::fromString(text);
    MYSQLW_CHECK_EQUAL(blob.size(), static_cast<std::size_t>(3));
    MYSQLW_CHECK(blob.toString() == text);
}

MYSQLW_TEST(Blob, nullPointerWithASizeIsRejected) {
    MYSQLW_CHECK_THROWS_AS(Blob(NULL, 4), mysqlw::UsageError);
    MYSQLW_CHECK_NOTHROW(Blob(NULL, 0));
}

MYSQLW_TEST(Blob, hexRendering) {
    const unsigned char raw[] = {0x00, 0x0f, 0xa5, 0xff};
    Blob blob(raw, sizeof(raw));
    MYSQLW_CHECK_EQUAL(blob.toHex(), std::string("000fa5ff"));
}

MYSQLW_TEST(Blob, bitColumnsReadAsBigEndianIntegers) {
    const unsigned char one[] = {0x01};
    MYSQLW_CHECK_EQUAL(Blob(one, 1).toUInt64(), static_cast<uint64_t>(1));

    const unsigned char two[] = {0x01, 0x00};
    MYSQLW_CHECK_EQUAL(Blob(two, 2).toUInt64(), static_cast<uint64_t>(256));

    const unsigned char eight[] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    MYSQLW_CHECK_EQUAL(Blob(eight, 8).toUInt64(), static_cast<uint64_t>(0xffffffffffffffffULL));

    MYSQLW_CHECK_EQUAL(Blob().toUInt64(), static_cast<uint64_t>(0));

    const unsigned char nine[9] = {0};
    MYSQLW_CHECK_THROWS_AS(Blob(nine, 9).toUInt64(), mysqlw::OutOfRangeError);
}

MYSQLW_TEST(Blob, comparison) {
    const unsigned char a[] = {1, 2, 3};
    const unsigned char b[] = {1, 2, 4};
    MYSQLW_CHECK(Blob(a, 3) == Blob(a, 3));
    MYSQLW_CHECK(Blob(a, 3) != Blob(b, 3));
    MYSQLW_CHECK(Blob(a, 3) != Blob(a, 2));
}

// ---------------------------------------------------------------------------
// Date
// ---------------------------------------------------------------------------

MYSQLW_TEST(Date, defaultIsTheZeroDate) {
    Date date;
    MYSQLW_CHECK(date.isZero());
    MYSQLW_CHECK(!date.isValidCalendarDate());
    MYSQLW_CHECK_EQUAL(date.toString(), std::string("0000-00-00"));
}

MYSQLW_TEST(Date, componentsAreKept) {
    Date date(2026, 12, 5);
    MYSQLW_CHECK_EQUAL(date.year(), 2026);
    MYSQLW_CHECK_EQUAL(date.month(), 12);
    MYSQLW_CHECK_EQUAL(date.day(), 5);
    MYSQLW_CHECK_EQUAL(date.toString(), std::string("2026-12-05"));
    MYSQLW_CHECK(date.isValidCalendarDate());
}

MYSQLW_TEST(Date, outOfProtocolRangeIsRejected) {
    MYSQLW_CHECK_THROWS_AS(Date(10000, 1, 1), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(Date(-1, 1, 1), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(Date(2026, 13, 1), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(Date(2026, 1, 32), mysqlw::OutOfRangeError);
}

MYSQLW_TEST(Date, impossibleCalendarDatesAreRepresentableButNotValid) {
    // MySQL can be configured to store these, so we must be able to hold them.
    Date february31(2024, 2, 31);
    MYSQLW_CHECK(!february31.isValidCalendarDate());
    MYSQLW_CHECK_EQUAL(february31.toString(), std::string("2024-02-31"));

    Date partiallyZero(2024, 0, 5);
    MYSQLW_CHECK(!partiallyZero.isZero());
    MYSQLW_CHECK(!partiallyZero.isValidCalendarDate());
}

MYSQLW_TEST(Date, leapYearRules) {
    MYSQLW_CHECK(Date(2024, 2, 29).isValidCalendarDate());   // divisible by 4
    MYSQLW_CHECK(!Date(2023, 2, 29).isValidCalendarDate());  // ordinary year
    MYSQLW_CHECK(!Date(1900, 2, 29).isValidCalendarDate());  // century, not leap
    MYSQLW_CHECK(Date(2000, 2, 29).isValidCalendarDate());   // divisible by 400
}

MYSQLW_TEST(Date, parsing) {
    MYSQLW_CHECK(Date::parse("2026-12-05") == Date(2026, 12, 5));
    MYSQLW_CHECK(Date::parse("0000-00-00") == Date());
    MYSQLW_CHECK_THROWS_AS(Date::parse("2026-12-5"), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Date::parse("2026/12/05"), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Date::parse("2026-12-05 "), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Date::parse(""), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Date::parse("2026-12-05T00:00:00"), mysqlw::TypeMismatchError);
}

MYSQLW_TEST(Date, ordering) {
    MYSQLW_CHECK(Date(2026, 1, 2) < Date(2026, 1, 3));
    MYSQLW_CHECK(Date(2026, 1, 31) < Date(2026, 2, 1));
    MYSQLW_CHECK(Date(2025, 12, 31) < Date(2026, 1, 1));
    MYSQLW_CHECK(!(Date(2026, 1, 1) < Date(2026, 1, 1)));
}

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------

MYSQLW_TEST(Time, defaultIsMidnight) {
    Time time;
    MYSQLW_CHECK_EQUAL(time.toString(), std::string("00:00:00"));
    MYSQLW_CHECK_EQUAL(time.totalMicroseconds(), static_cast<int64_t>(0));
    MYSQLW_CHECK(!time.isNegative());
}

MYSQLW_TEST(Time, theFullMySqlRangeIsRepresentable) {
    // TIME is a signed duration, not a clock reading: -838:59:59 .. 838:59:59.
    Time high(838, 59, 59);
    MYSQLW_CHECK_EQUAL(high.toString(), std::string("838:59:59"));

    Time low(838, 59, 59, 0, true);
    MYSQLW_CHECK_EQUAL(low.toString(), std::string("-838:59:59"));
    MYSQLW_CHECK(low.isNegative());
    MYSQLW_CHECK_EQUAL(low.totalMicroseconds(), -high.totalMicroseconds());

    MYSQLW_CHECK_THROWS_AS(Time(839, 0, 0), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(Time(0, 60, 0), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(Time(0, 0, 60), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(Time(0, 0, 0, 1000000), mysqlw::OutOfRangeError);
}

MYSQLW_TEST(Time, microseconds) {
    Time time(1, 2, 3, 400500);
    MYSQLW_CHECK_EQUAL(time.toString(), std::string("01:02:03.400500"));
    MYSQLW_CHECK_EQUAL(time.totalMicroseconds(),
                       static_cast<int64_t>(((1 * 60 + 2) * 60 + 3) * 1000000LL + 400500));
}

MYSQLW_TEST(Time, parsing) {
    MYSQLW_CHECK(Time::parse("01:02:03") == Time(1, 2, 3));
    MYSQLW_CHECK(Time::parse("838:59:59") == Time(838, 59, 59));
    MYSQLW_CHECK(Time::parse("-838:59:59") == Time(838, 59, 59, 0, true));
    MYSQLW_CHECK(Time::parse("00:00:00.5") == Time(0, 0, 0, 500000));
    MYSQLW_CHECK(Time::parse("00:00:00.000001") == Time(0, 0, 0, 1));
    MYSQLW_CHECK_THROWS_AS(Time::parse("1:2:3"), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Time::parse("0000:00:00"), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Time::parse("00:00:00."), mysqlw::TypeMismatchError);
    // Seven fractional digits would have to be rounded; we refuse instead.
    MYSQLW_CHECK_THROWS_AS(Time::parse("00:00:00.1234567"), mysqlw::TypeMismatchError);
}

MYSQLW_TEST(Time, negativeAndPositiveZeroCompareEqual) {
    MYSQLW_CHECK(Time(0, 0, 0, 0, true) == Time(0, 0, 0, 0, false));
}

MYSQLW_TEST(Time, orderingFollowsTheSign) {
    MYSQLW_CHECK(Time(1, 0, 0, 0, true) < Time(0, 0, 1));
    MYSQLW_CHECK(Time(0, 0, 1) < Time(0, 0, 2));
}

// ---------------------------------------------------------------------------
// DateTime
// ---------------------------------------------------------------------------

MYSQLW_TEST(DateTime, defaultIsTheZeroTimestamp) {
    DateTime value;
    MYSQLW_CHECK(value.isZero());
    MYSQLW_CHECK_EQUAL(value.toString(), std::string("0000-00-00 00:00:00"));
}

MYSQLW_TEST(DateTime, componentsAreKept) {
    DateTime value(2026, 12, 5, 20, 15, 1, 123456);
    MYSQLW_CHECK_EQUAL(value.year(), 2026);
    MYSQLW_CHECK_EQUAL(value.hour(), 20);
    MYSQLW_CHECK_EQUAL(value.microsecond(), static_cast<uint32_t>(123456));
    MYSQLW_CHECK_EQUAL(value.toString(), std::string("2026-12-05 20:15:01.123456"));
    MYSQLW_CHECK(value.date() == Date(2026, 12, 5));
}

MYSQLW_TEST(DateTime, isAClockReadingNotADuration) {
    MYSQLW_CHECK_THROWS_AS(DateTime(2026, 1, 1, 24, 0, 0), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(DateTime(2026, 1, 1, 0, 60, 0), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(DateTime(2026, 1, 1, 0, 0, 60), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_NOTHROW(DateTime(2026, 1, 1, 23, 59, 59, 999999));
}

MYSQLW_TEST(DateTime, parsing) {
    MYSQLW_CHECK(DateTime::parse("2026-12-05 20:15:01") == DateTime(2026, 12, 5, 20, 15, 1));
    MYSQLW_CHECK(DateTime::parse("2026-12-05T20:15:01") == DateTime(2026, 12, 5, 20, 15, 1));
    MYSQLW_CHECK(DateTime::parse("2026-12-05 20:15:01.5") == DateTime(2026, 12, 5, 20, 15, 1, 500000));
    MYSQLW_CHECK(DateTime::parse("0000-00-00 00:00:00") == DateTime());
    MYSQLW_CHECK_THROWS_AS(DateTime::parse("2026-12-05"), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(DateTime::parse("2026-12-05 20:15"), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(DateTime::parse("2026-12-05  20:15:01"), mysqlw::TypeMismatchError);
}

MYSQLW_TEST(DateTime, ordering) {
    MYSQLW_CHECK(DateTime(2026, 1, 1, 0, 0, 0) < DateTime(2026, 1, 1, 0, 0, 1));
    MYSQLW_CHECK(DateTime(2026, 1, 1, 0, 0, 0, 1) < DateTime(2026, 1, 1, 0, 0, 0, 2));
    MYSQLW_CHECK(DateTime(2025, 12, 31, 23, 59, 59) < DateTime(2026, 1, 1, 0, 0, 0));
}

// ---------------------------------------------------------------------------
// Decimal
// ---------------------------------------------------------------------------

MYSQLW_TEST(Decimal, defaultIsZero) {
    Decimal value;
    MYSQLW_CHECK(value.isZero());
    MYSQLW_CHECK_EQUAL(value.text(), std::string("0"));
}

MYSQLW_TEST(Decimal, keepsTheExactTextTheServerSent) {
    // This is the whole point of the type: DECIMAL(20,6) does not survive a
    // trip through a double.
    Decimal value("12345678901234.567890");
    MYSQLW_CHECK_EQUAL(value.text(), std::string("12345678901234.567890"));
}

MYSQLW_TEST(Decimal, syntaxIsValidated) {
    MYSQLW_CHECK_NOTHROW(Decimal("0"));
    MYSQLW_CHECK_NOTHROW(Decimal("-1.5"));
    MYSQLW_CHECK_NOTHROW(Decimal("+1.5"));
    MYSQLW_CHECK_NOTHROW(Decimal(".5"));
    MYSQLW_CHECK_NOTHROW(Decimal("5."));
    MYSQLW_CHECK_THROWS_AS(Decimal(""), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Decimal("."), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Decimal("1e5"), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Decimal("1.2.3"), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Decimal(" 1"), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Decimal("1 "), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Decimal("abc"), mysqlw::TypeMismatchError);
}

MYSQLW_TEST(Decimal, normalisation) {
    MYSQLW_CHECK_EQUAL(Decimal("1.10").normalized(), std::string("1.1"));
    MYSQLW_CHECK_EQUAL(Decimal("+01.1").normalized(), std::string("1.1"));
    MYSQLW_CHECK_EQUAL(Decimal("000").normalized(), std::string("0"));
    MYSQLW_CHECK_EQUAL(Decimal("-0.0").normalized(), std::string("0"));
    MYSQLW_CHECK_EQUAL(Decimal("-0.50").normalized(), std::string("-0.5"));
    MYSQLW_CHECK_EQUAL(Decimal(".5").normalized(), std::string("0.5"));
    MYSQLW_CHECK_EQUAL(Decimal("5.").normalized(), std::string("5"));
    MYSQLW_CHECK_EQUAL(Decimal("100.00").normalized(), std::string("100"));
}

MYSQLW_TEST(Decimal, equalityIsNumericNotTextual) {
    MYSQLW_CHECK(Decimal("1.10") == Decimal("1.1"));
    MYSQLW_CHECK(Decimal("-0.0") == Decimal("0"));
    MYSQLW_CHECK(Decimal("1.1") != Decimal("1.2"));
    MYSQLW_CHECK(Decimal("1") != Decimal("-1"));
}

MYSQLW_TEST(Decimal, signAndZero) {
    MYSQLW_CHECK(Decimal("-1").isNegative());
    MYSQLW_CHECK(!Decimal("-0.0").isNegative());
    MYSQLW_CHECK(Decimal("0.000").isZero());
    MYSQLW_CHECK(!Decimal("0.001").isZero());
}

MYSQLW_TEST(Decimal, integerConversionIsExactOrItThrows) {
    MYSQLW_CHECK_EQUAL(Decimal("42").toInt64(), static_cast<int64_t>(42));
    MYSQLW_CHECK_EQUAL(Decimal("-42.000").toInt64(), static_cast<int64_t>(-42));
    MYSQLW_CHECK_EQUAL(Decimal("9223372036854775807").toInt64(),
                       static_cast<int64_t>(9223372036854775807LL));
    MYSQLW_CHECK_THROWS_AS(Decimal("42.5").toInt64(), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Decimal("9223372036854775808").toInt64(), mysqlw::OutOfRangeError);

    MYSQLW_CHECK_EQUAL(Decimal("18446744073709551615").toUInt64(),
                       static_cast<uint64_t>(18446744073709551615ULL));
    MYSQLW_CHECK_THROWS_AS(Decimal("-1").toUInt64(), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(Decimal("18446744073709551616").toUInt64(), mysqlw::OutOfRangeError);
}

MYSQLW_TEST(Decimal, isIntegral) {
    MYSQLW_CHECK(Decimal("5").isIntegral());
    MYSQLW_CHECK(Decimal("5.000").isIntegral());
    MYSQLW_CHECK(!Decimal("5.001").isIntegral());
}

MYSQLW_TEST(Decimal, lossyConversionsMustBeAskedForByName) {
    MYSQLW_CHECK(Decimal("1.5").toDouble() == 1.5);
    MYSQLW_CHECK(Decimal("-0.25").toDouble() == -0.25);
}

MYSQLW_TEST(Decimal, fromIntegers) {
    MYSQLW_CHECK_EQUAL(Decimal::fromInt64(-7).text(), std::string("-7"));
    MYSQLW_CHECK_EQUAL(Decimal::fromUInt64(18446744073709551615ULL).text(),
                       std::string("18446744073709551615"));
}

// ---------------------------------------------------------------------------
// ColumnType helpers
// ---------------------------------------------------------------------------

MYSQLW_TEST(ColumnType, classification) {
    using mysqlw::ColumnType;
    MYSQLW_CHECK(mysqlw::isIntegerType(ColumnType::BigInt));
    MYSQLW_CHECK(mysqlw::isIntegerType(ColumnType::Year));
    MYSQLW_CHECK(!mysqlw::isIntegerType(ColumnType::Decimal));

    MYSQLW_CHECK(mysqlw::isBinaryType(ColumnType::Blob));
    MYSQLW_CHECK(mysqlw::isBinaryType(ColumnType::Bit));
    MYSQLW_CHECK(!mysqlw::isBinaryType(ColumnType::Text));

    MYSQLW_CHECK(mysqlw::isTemporalType(ColumnType::Timestamp));
    MYSQLW_CHECK(!mysqlw::isTemporalType(ColumnType::Int));

    MYSQLW_CHECK_EQUAL(std::string(mysqlw::toString(ColumnType::VarChar)), std::string("VARCHAR"));
}
