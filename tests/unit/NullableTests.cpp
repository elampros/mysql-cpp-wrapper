#include "Test.hpp"

#include "mysqlw/Nullable.hpp"

#include <string>

using mysqlw::Nullable;
using mysqlw::null;

namespace {

/// Counts constructions and destructions, so the tests can prove that
/// Nullable manages the lifetime of a non-trivial payload correctly.
struct Tracked {
    static int liveCount;
    int value;

    explicit Tracked(int initial = 0) : value(initial) { ++liveCount; }
    Tracked(const Tracked& other) : value(other.value) { ++liveCount; }
    Tracked(Tracked&& other) : value(other.value) { other.value = -1; ++liveCount; }
    Tracked& operator=(const Tracked& other) { value = other.value; return *this; }
    Tracked& operator=(Tracked&& other) { value = other.value; other.value = -1; return *this; }
    ~Tracked() { --liveCount; }
};

int Tracked::liveCount = 0;

} // namespace

MYSQLW_TEST(Nullable, defaultConstructedIsNull) {
    Nullable<int> value;
    MYSQLW_CHECK(value.isNull());
    MYSQLW_CHECK(!value.hasValue());
    MYSQLW_CHECK(!static_cast<bool>(value));
    MYSQLW_CHECK(value == null);
}

MYSQLW_TEST(Nullable, constructedFromNullTagIsNull) {
    Nullable<std::string> value = null;
    MYSQLW_CHECK(value.isNull());
}

MYSQLW_TEST(Nullable, holdsAValue) {
    Nullable<int> value(42);
    MYSQLW_REQUIRE(value.hasValue());
    MYSQLW_CHECK_EQUAL(value.value(), 42);
    MYSQLW_CHECK_EQUAL(*value, 42);
    MYSQLW_CHECK(value != null);
}

MYSQLW_TEST(Nullable, readingAnEmptyValueThrowsRatherThanMisbehaving) {
    Nullable<int> value;
    MYSQLW_CHECK_THROWS_AS(value.value(), mysqlw::NullValueError);
    MYSQLW_CHECK_THROWS_AS(*value, mysqlw::NullValueError);
    const Nullable<std::string> text;
    MYSQLW_CHECK_THROWS_AS(text->size(), mysqlw::NullValueError);
}

MYSQLW_TEST(Nullable, valueOrDoesNotThrow) {
    Nullable<int> empty;
    Nullable<int> filled(7);
    MYSQLW_CHECK_EQUAL(empty.valueOr(99), 99);
    MYSQLW_CHECK_EQUAL(filled.valueOr(99), 7);
}

MYSQLW_TEST(Nullable, assignmentAndReset) {
    Nullable<std::string> value;
    value = std::string("hello");
    MYSQLW_REQUIRE(value.hasValue());
    MYSQLW_CHECK_EQUAL(value.value(), std::string("hello"));

    value = std::string("world");
    MYSQLW_CHECK_EQUAL(value.value(), std::string("world"));

    value = null;
    MYSQLW_CHECK(value.isNull());

    value.reset();
    MYSQLW_CHECK(value.isNull());
}

MYSQLW_TEST(Nullable, copyAndMove) {
    Nullable<std::string> source(std::string("payload"));
    Nullable<std::string> copy(source);
    MYSQLW_CHECK_EQUAL(copy.value(), std::string("payload"));
    MYSQLW_CHECK_EQUAL(source.value(), std::string("payload"));

    Nullable<std::string> moved(std::move(source));
    MYSQLW_CHECK_EQUAL(moved.value(), std::string("payload"));

    Nullable<std::string> empty;
    Nullable<std::string> copyOfEmpty(empty);
    MYSQLW_CHECK(copyOfEmpty.isNull());
}

MYSQLW_TEST(Nullable, selfAssignmentKeepsTheValue) {
    Nullable<std::string> value(std::string("intact"));
    const Nullable<std::string>& alias = value;
    value = alias;
    MYSQLW_CHECK_EQUAL(value.value(), std::string("intact"));
}

MYSQLW_TEST(Nullable, emplaceConstructsInPlace) {
    Nullable<std::string> value;
    value.emplace(5, 'x');
    MYSQLW_CHECK_EQUAL(value.value(), std::string("xxxxx"));
    value.emplace(2, 'y');
    MYSQLW_CHECK_EQUAL(value.value(), std::string("yy"));
}

MYSQLW_TEST(Nullable, lifetimeOfThePayloadIsManaged) {
    Tracked::liveCount = 0;
    {
        Nullable<Tracked> value(Tracked(1));
        MYSQLW_CHECK_EQUAL(Tracked::liveCount, 1);
        {
            Nullable<Tracked> copy(value);
            MYSQLW_CHECK_EQUAL(Tracked::liveCount, 2);
        }
        MYSQLW_CHECK_EQUAL(Tracked::liveCount, 1);
        value.reset();
        MYSQLW_CHECK_EQUAL(Tracked::liveCount, 0);
        value.emplace(3);
        MYSQLW_CHECK_EQUAL(Tracked::liveCount, 1);
    }
    MYSQLW_CHECK_EQUAL(Tracked::liveCount, 0);
}

MYSQLW_TEST(Nullable, comparison) {
    Nullable<int> a(1);
    Nullable<int> b(1);
    Nullable<int> c(2);
    Nullable<int> empty;
    Nullable<int> alsoEmpty;

    MYSQLW_CHECK(a == b);
    MYSQLW_CHECK(a != c);
    MYSQLW_CHECK(empty == alsoEmpty);
    MYSQLW_CHECK(a != empty);
    MYSQLW_CHECK(a == 1);
    MYSQLW_CHECK(1 == a);
    MYSQLW_CHECK(a != 2);
    MYSQLW_CHECK(empty != 1);
}

MYSQLW_TEST(Nullable, swapCoversEveryCombination) {
    Nullable<std::string> filled(std::string("a"));
    Nullable<std::string> empty;

    filled.swap(empty);
    MYSQLW_CHECK(filled.isNull());
    MYSQLW_CHECK_EQUAL(empty.value(), std::string("a"));

    Nullable<std::string> other(std::string("b"));
    empty.swap(other);
    MYSQLW_CHECK_EQUAL(empty.value(), std::string("b"));
    MYSQLW_CHECK_EQUAL(other.value(), std::string("a"));
}

MYSQLW_TEST(Nullable, makeNullableDeducesTheType) {
    auto value = mysqlw::makeNullable(std::string("deduced"));
    MYSQLW_CHECK_EQUAL(value.value(), std::string("deduced"));
}
