#include "Test.hpp"

#include "mysqlw/Value.hpp"

#include <limits>
#include <string>

using mysqlw::Blob;
using mysqlw::Date;
using mysqlw::DateTime;
using mysqlw::Decimal;
using mysqlw::Nullable;
using mysqlw::Time;
using mysqlw::Value;
using mysqlw::ValueType;

MYSQLW_TEST(Value, defaultIsNull) {
    Value value;
    MYSQLW_CHECK(value.isNull());
    MYSQLW_CHECK(value.type() == ValueType::Null);
    MYSQLW_CHECK_EQUAL(value.toDisplayString(), std::string("NULL"));
}

MYSQLW_TEST(Value, nullTagConstructs) {
    Value value(mysqlw::null);
    MYSQLW_CHECK(value.isNull());
}

MYSQLW_TEST(Value, aNullCharPointerBecomesSqlNull) {
    Value value(static_cast<const char*>(NULL));
    MYSQLW_CHECK(value.isNull());
}

MYSQLW_TEST(Value, storedTypeIsReported) {
    MYSQLW_CHECK(Value(static_cast<int64_t>(1)).type() == ValueType::Int64);
    MYSQLW_CHECK(Value(static_cast<uint64_t>(1)).type() == ValueType::UInt64);
    MYSQLW_CHECK(Value(1.5).type() == ValueType::Double);
    MYSQLW_CHECK(Value(std::string("x")).type() == ValueType::String);
    MYSQLW_CHECK(Value(Blob()).type() == ValueType::Blob);
    MYSQLW_CHECK(Value(Date(2026, 1, 1)).type() == ValueType::Date);
    MYSQLW_CHECK(Value(Time(1, 0, 0)).type() == ValueType::Time);
    MYSQLW_CHECK(Value(DateTime(2026, 1, 1, 1, 0, 0)).type() == ValueType::DateTime);
    MYSQLW_CHECK(Value(Decimal("1.5")).type() == ValueType::Decimal);
    MYSQLW_CHECK(Value(true).type() == ValueType::Int64);
}

// ---------------------------------------------------------------------------
// Exact accessors
// ---------------------------------------------------------------------------

MYSQLW_TEST(Value, exactAccessorsReturnWhatWasStored) {
    MYSQLW_CHECK_EQUAL(Value(static_cast<int64_t>(-5)).asInt64(), static_cast<int64_t>(-5));
    MYSQLW_CHECK_EQUAL(Value(static_cast<uint64_t>(5)).asUInt64(), static_cast<uint64_t>(5));
    MYSQLW_CHECK(Value(2.5).asDouble() == 2.5);
    MYSQLW_CHECK_EQUAL(Value(std::string("text")).asString(), std::string("text"));
    MYSQLW_CHECK(Value(Date(2026, 12, 5)).asDate() == Date(2026, 12, 5));
    MYSQLW_CHECK(Value(Time(2, 3, 4, 5, true)).asTime() == Time(2, 3, 4, 5, true));
    MYSQLW_CHECK(Value(DateTime(2026, 12, 5, 1, 2, 3, 4)).asDateTime() ==
                 DateTime(2026, 12, 5, 1, 2, 3, 4));
    MYSQLW_CHECK(Value(Decimal("1.50")).asDecimal() == Decimal("1.5"));
}

MYSQLW_TEST(Value, exactAccessorsRefuseTheWrongType) {
    Value text(std::string("not a number"));
    MYSQLW_CHECK_THROWS_AS(text.asInt64(), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(text.asDouble(), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(text.asBlob(), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(text.asDate(), mysqlw::TypeMismatchError);

    Value number(static_cast<int64_t>(1));
    MYSQLW_CHECK_THROWS_AS(number.asString(), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(number.asUInt64(), mysqlw::TypeMismatchError);
}

MYSQLW_TEST(Value, readingNullThrowsNullValueErrorNotTypeMismatch) {
    Value value;
    MYSQLW_CHECK_THROWS_AS(value.asInt64(), mysqlw::NullValueError);
    MYSQLW_CHECK_THROWS_AS(value.asString(), mysqlw::NullValueError);
    MYSQLW_CHECK_THROWS_AS(value.get<int>(), mysqlw::NullValueError);
    MYSQLW_CHECK_THROWS_AS(value.get<std::string>(), mysqlw::NullValueError);
    MYSQLW_CHECK_THROWS_AS(value.get<double>(), mysqlw::NullValueError);
    MYSQLW_CHECK_THROWS_AS(value.get<bool>(), mysqlw::NullValueError);
    MYSQLW_CHECK_THROWS_AS(value.get<Decimal>(), mysqlw::NullValueError);
}

// ---------------------------------------------------------------------------
// get<T>()
// ---------------------------------------------------------------------------

MYSQLW_TEST(Value, integersAreRangeChecked) {
    Value small(static_cast<int64_t>(127));
    MYSQLW_CHECK_EQUAL(small.get<signed char>(), static_cast<signed char>(127));

    Value tooBigForAByte(static_cast<int64_t>(128));
    MYSQLW_CHECK_THROWS_AS(tooBigForAByte.get<signed char>(), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_EQUAL(tooBigForAByte.get<short>(), static_cast<short>(128));

    Value negative(static_cast<int64_t>(-1));
    MYSQLW_CHECK_EQUAL(negative.get<int>(), -1);
    MYSQLW_CHECK_THROWS_AS(negative.get<unsigned int>(), mysqlw::OutOfRangeError);

    Value big(static_cast<uint64_t>(18446744073709551615ULL));
    MYSQLW_CHECK_EQUAL(big.get<unsigned long long>(), 18446744073709551615ULL);
    MYSQLW_CHECK_THROWS_AS(big.get<long long>(), mysqlw::OutOfRangeError);

    Value edge(static_cast<int64_t>(std::numeric_limits<int64_t>::min()));
    MYSQLW_CHECK_EQUAL(edge.get<long long>(),
                       static_cast<long long>(std::numeric_limits<int64_t>::min()));
}

MYSQLW_TEST(Value, unsignedAndSignedCrossOverSafely) {
    Value unsignedSmall(static_cast<uint64_t>(5));
    MYSQLW_CHECK_EQUAL(unsignedSmall.get<int>(), 5);

    Value signedSmall(static_cast<int64_t>(5));
    MYSQLW_CHECK_EQUAL(signedSmall.get<unsigned int>(), 5u);
}

MYSQLW_TEST(Value, boolOnlyAcceptsZeroAndOne) {
    MYSQLW_CHECK_EQUAL(Value(static_cast<int64_t>(0)).get<bool>(), false);
    MYSQLW_CHECK_EQUAL(Value(static_cast<int64_t>(1)).get<bool>(), true);
    MYSQLW_CHECK_EQUAL(Value(static_cast<uint64_t>(1)).get<bool>(), true);
    MYSQLW_CHECK_THROWS_AS(Value(static_cast<int64_t>(2)).get<bool>(), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(Value(static_cast<int64_t>(-1)).get<bool>(), mysqlw::OutOfRangeError);
    MYSQLW_CHECK_THROWS_AS(Value(std::string("1")).get<bool>(), mysqlw::TypeMismatchError);
}

MYSQLW_TEST(Value, doublesRefuseIntegersThatWouldLosePrecision) {
    MYSQLW_CHECK(Value(1.5).get<double>() == 1.5);
    MYSQLW_CHECK(Value(static_cast<int64_t>(3)).get<double>() == 3.0);

    // 2^53 is the last integer a double can hold exactly.
    Value exact(static_cast<int64_t>(9007199254740992LL));
    MYSQLW_CHECK(exact.get<double>() == 9007199254740992.0);

    Value inexact(static_cast<int64_t>(9007199254740993LL));
    MYSQLW_CHECK_THROWS_AS(inexact.get<double>(), mysqlw::OutOfRangeError);
}

MYSQLW_TEST(Value, floatAcceptsOnlyValuesItCanHoldExactly) {
    Value fromFloatColumn(static_cast<double>(1.5f));
    MYSQLW_CHECK(fromFloatColumn.get<float>() == 1.5f);

    Value genuineDouble(0.1);
    MYSQLW_CHECK_THROWS_AS(genuineDouble.get<float>(), mysqlw::OutOfRangeError);
    MYSQLW_CHECK(genuineDouble.get<double>() == 0.1);
}

MYSQLW_TEST(Value, decimalsAreNeverConvertedToDoubleBehindYourBack) {
    Value value(Decimal("0.1"));
    MYSQLW_CHECK_THROWS_AS(value.get<double>(), mysqlw::TypeMismatchError);
    // The explicit route is available and says what it costs.
    MYSQLW_CHECK(value.asDecimal().toDouble() == 0.1);
}

MYSQLW_TEST(Value, decimalsConvertToIntegersOnlyWhenExact) {
    MYSQLW_CHECK_EQUAL(Value(Decimal("42.000")).get<int>(), 42);
    MYSQLW_CHECK_THROWS_AS(Value(Decimal("42.5")).get<int>(), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(Value(Decimal("99999")).get<signed char>(), mysqlw::OutOfRangeError);
}

MYSQLW_TEST(Value, stringsComeFromTextAndDecimalOnly) {
    MYSQLW_CHECK_EQUAL(Value(std::string("abc")).get<std::string>(), std::string("abc"));
    MYSQLW_CHECK_EQUAL(Value(Decimal("1.50")).get<std::string>(), std::string("1.50"));
    MYSQLW_CHECK_THROWS_AS(Value(static_cast<int64_t>(5)).get<std::string>(),
                           mysqlw::TypeMismatchError);
}

MYSQLW_TEST(Value, binaryColumnsRefuseToPassAsText) {
    Value value(Blob::fromString(std::string("a\0b", 3)));
    MYSQLW_CHECK_THROWS_AS(value.get<std::string>(), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_EQUAL(value.get<Blob>().size(), static_cast<std::size_t>(3));
}

MYSQLW_TEST(Value, temporalTypesDoNotConvertIntoEachOther) {
    Value date(Date(2026, 1, 1));
    MYSQLW_CHECK_THROWS_AS(date.get<DateTime>(), mysqlw::TypeMismatchError);
    MYSQLW_CHECK_THROWS_AS(date.get<Time>(), mysqlw::TypeMismatchError);

    Value dateTime(DateTime(2026, 1, 1, 0, 0, 0));
    MYSQLW_CHECK_THROWS_AS(dateTime.get<Date>(), mysqlw::TypeMismatchError);
    MYSQLW_CHECK(dateTime.get<DateTime>().date() == Date(2026, 1, 1));
}

MYSQLW_TEST(Value, integersBecomeDecimalsExactly) {
    MYSQLW_CHECK(Value(static_cast<int64_t>(-7)).get<Decimal>() == Decimal("-7"));
    MYSQLW_CHECK(Value(static_cast<uint64_t>(18446744073709551615ULL)).get<Decimal>() ==
                 Decimal("18446744073709551615"));
}

// ---------------------------------------------------------------------------
// getOpt<T>()
// ---------------------------------------------------------------------------

MYSQLW_TEST(Value, getOptTurnsNullIntoAnEmptyNullable) {
    Value nullValue;
    Nullable<int> number = nullValue.getOpt<int>();
    MYSQLW_CHECK(number.isNull());

    Nullable<std::string> text = nullValue.getOpt<std::string>();
    MYSQLW_CHECK(text.isNull());
}

MYSQLW_TEST(Value, getOptStillValidatesWhenAValueIsPresent) {
    Value value(static_cast<int64_t>(300));
    MYSQLW_CHECK_EQUAL(value.getOpt<int>().value(), 300);
    MYSQLW_CHECK_THROWS_AS(value.getOpt<signed char>(), mysqlw::OutOfRangeError);
}

// ---------------------------------------------------------------------------
// Display and comparison
// ---------------------------------------------------------------------------

MYSQLW_TEST(Value, displayStrings) {
    MYSQLW_CHECK_EQUAL(Value(static_cast<int64_t>(-12)).toDisplayString(), std::string("-12"));
    MYSQLW_CHECK_EQUAL(Value(std::string("hi")).toDisplayString(), std::string("'hi'"));
    MYSQLW_CHECK_EQUAL(Value(Decimal("1.50")).toDisplayString(), std::string("1.50"));
    MYSQLW_CHECK_EQUAL(Value(Date(2026, 12, 5)).toDisplayString(), std::string("2026-12-05"));

    const unsigned char raw[] = {0xde, 0xad};
    MYSQLW_CHECK_EQUAL(Value(Blob(raw, 2)).toDisplayString(), std::string("0xdead"));

    const std::string longText(200, 'a');
    const std::string shown = Value(longText).toDisplayString(10);
    MYSQLW_CHECK_EQUAL(shown, std::string("'aaaaaaaaaa...'"));
}

MYSQLW_TEST(Value, equality) {
    MYSQLW_CHECK(Value() == Value());
    MYSQLW_CHECK(Value(static_cast<int64_t>(1)) == Value(static_cast<int64_t>(1)));
    MYSQLW_CHECK(Value(static_cast<int64_t>(1)) != Value(static_cast<uint64_t>(1)));
    MYSQLW_CHECK(Value(std::string("a")) != Value(std::string("b")));
    MYSQLW_CHECK(Value(Decimal("1.10")) == Value(Decimal("1.1")));
    MYSQLW_CHECK(Value() != Value(static_cast<int64_t>(0)));
}
