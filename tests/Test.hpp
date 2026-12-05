// A very small test framework.
//
// The project deliberately has no third party dependencies: the oldest
// platform we support is CentOS 7, where fetching and building an external
// test framework is friction we do not need. This header is all there is.
//
//   MYSQLW_TEST(Suite, name) { ... }        registers a test
//   MYSQLW_CHECK(expression)                records a failure, keeps going
//   MYSQLW_REQUIRE(expression)              records a failure, ends the test
//   MYSQLW_CHECK_EQUAL(a, b)                compares and prints both sides
//   MYSQLW_CHECK_THROWS_AS(expr, Type)      expects that exact exception type
//   MYSQLW_CHECK_THROWS(expr)               expects any exception
//   MYSQLW_CHECK_NOTHROW(expr)              expects no exception
//   MYSQLW_SKIP("reason")                   ends the test, reports it skipped
#ifndef MYSQLW_TESTS_TEST_HPP
#define MYSQLW_TESTS_TEST_HPP

#include <exception>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace mysqlw {
namespace test {

/// Thrown by MYSQLW_REQUIRE to end the current test immediately.
struct AbortTest {};

/// Thrown by MYSQLW_SKIP.
struct SkipTest {
    std::string reason;
    explicit SkipTest(std::string text) : reason(std::move(text)) {}
};

typedef void (*TestFunction)();

struct TestCase {
    std::string suite;
    std::string name;
    TestFunction function;
};

/// All registered tests, in registration order.
std::vector<TestCase>& registry();

struct Registrar {
    Registrar(const char* suite, const char* name, TestFunction function);
};

/// Records a failure against the test that is currently running.
void reportFailure(const char* file, int line, const std::string& text);

// --- Printing ---------------------------------------------------------------

template <typename T>
struct IsStreamable {
    template <typename U>
    static auto probe(int)
        -> decltype(std::declval<std::ostream&>() << std::declval<const U&>(), std::true_type());
    template <typename U>
    static std::false_type probe(...);
    static const bool value = decltype(probe<T>(0))::value;
};

template <typename T>
typename std::enable_if<IsStreamable<T>::value, std::string>::type describe(const T& value) {
    std::ostringstream out;
    out << value;
    return out.str();
}

template <typename T>
typename std::enable_if<!IsStreamable<T>::value, std::string>::type describe(const T&) {
    return "<value of a type that cannot be printed>";
}

inline std::string describe(bool value) { return value ? "true" : "false"; }

inline std::string describe(const std::string& value) { return "\"" + value + "\""; }

inline std::string describe(const char* value) {
    return value == NULL ? std::string("(null)") : "\"" + std::string(value) + "\"";
}

} // namespace test
} // namespace mysqlw

#define MYSQLW_TEST_CONCATENATE_INNER(a, b) a##b
#define MYSQLW_TEST_CONCATENATE(a, b) MYSQLW_TEST_CONCATENATE_INNER(a, b)

#define MYSQLW_TEST(suite, name)                                                       \
    static void MYSQLW_TEST_CONCATENATE(mysqlw_test_, MYSQLW_TEST_CONCATENATE(suite, MYSQLW_TEST_CONCATENATE(_, name)))(); \
    static ::mysqlw::test::Registrar                                                   \
        MYSQLW_TEST_CONCATENATE(mysqlw_registrar_, MYSQLW_TEST_CONCATENATE(suite, MYSQLW_TEST_CONCATENATE(_, name)))(     \
            #suite, #name,                                                             \
            &MYSQLW_TEST_CONCATENATE(mysqlw_test_, MYSQLW_TEST_CONCATENATE(suite, MYSQLW_TEST_CONCATENATE(_, name))));    \
    static void MYSQLW_TEST_CONCATENATE(mysqlw_test_, MYSQLW_TEST_CONCATENATE(suite, MYSQLW_TEST_CONCATENATE(_, name)))()

#define MYSQLW_CHECK(expression)                                                       \
    do {                                                                               \
        if (!(expression)) {                                                           \
            ::mysqlw::test::reportFailure(__FILE__, __LINE__,                          \
                                          "CHECK failed: " #expression);               \
        }                                                                              \
    } while (false)

#define MYSQLW_REQUIRE(expression)                                                     \
    do {                                                                               \
        if (!(expression)) {                                                           \
            ::mysqlw::test::reportFailure(__FILE__, __LINE__,                          \
                                          "REQUIRE failed: " #expression);             \
            throw ::mysqlw::test::AbortTest();                                         \
        }                                                                              \
    } while (false)

#define MYSQLW_CHECK_EQUAL(left, right)                                                \
    do {                                                                               \
        const auto mysqlwLeft = (left);                                                \
        const auto mysqlwRight = (right);                                              \
        if (!(mysqlwLeft == mysqlwRight)) {                                            \
            ::mysqlw::test::reportFailure(                                             \
                __FILE__, __LINE__,                                                    \
                std::string("CHECK_EQUAL failed: " #left " == " #right "\n      left:  ") + \
                    ::mysqlw::test::describe(mysqlwLeft) + "\n      right: " +         \
                    ::mysqlw::test::describe(mysqlwRight));                            \
        }                                                                              \
    } while (false)

#define MYSQLW_REQUIRE_EQUAL(left, right)                                              \
    do {                                                                               \
        const auto mysqlwLeft = (left);                                                \
        const auto mysqlwRight = (right);                                              \
        if (!(mysqlwLeft == mysqlwRight)) {                                            \
            ::mysqlw::test::reportFailure(                                             \
                __FILE__, __LINE__,                                                    \
                std::string("REQUIRE_EQUAL failed: " #left " == " #right "\n      left:  ") + \
                    ::mysqlw::test::describe(mysqlwLeft) + "\n      right: " +         \
                    ::mysqlw::test::describe(mysqlwRight));                            \
            throw ::mysqlw::test::AbortTest();                                         \
        }                                                                              \
    } while (false)

#define MYSQLW_CHECK_THROWS_AS(expression, ExceptionType)                              \
    do {                                                                               \
        bool mysqlwThrewExpected = false;                                              \
        std::string mysqlwOther;                                                       \
        try {                                                                          \
            (void)(expression);                                                        \
        } catch (const ExceptionType&) {                                               \
            mysqlwThrewExpected = true;                                                \
        } catch (const ::mysqlw::test::AbortTest&) {                                   \
            throw;                                                                     \
        } catch (const std::exception& mysqlwCaught) {                                 \
            mysqlwOther = std::string("a different exception: ") + mysqlwCaught.what(); \
        } catch (...) {                                                                \
            mysqlwOther = "a non-standard exception";                                  \
        }                                                                              \
        if (!mysqlwThrewExpected) {                                                    \
            ::mysqlw::test::reportFailure(                                             \
                __FILE__, __LINE__,                                                    \
                std::string("expected " #expression " to throw " #ExceptionType        \
                            " but got ") +                                             \
                    (mysqlwOther.empty() ? std::string("no exception") : mysqlwOther)); \
        }                                                                              \
    } while (false)

#define MYSQLW_CHECK_THROWS(expression)                                                \
    do {                                                                               \
        bool mysqlwThrew = false;                                                      \
        try {                                                                          \
            (void)(expression);                                                        \
        } catch (const ::mysqlw::test::AbortTest&) {                                   \
            throw;                                                                     \
        } catch (...) {                                                                \
            mysqlwThrew = true;                                                        \
        }                                                                              \
        if (!mysqlwThrew) {                                                            \
            ::mysqlw::test::reportFailure(__FILE__, __LINE__,                           \
                                          "expected " #expression " to throw");        \
        }                                                                              \
    } while (false)

#define MYSQLW_CHECK_NOTHROW(expression)                                               \
    do {                                                                               \
        try {                                                                          \
            (void)(expression);                                                        \
        } catch (const ::mysqlw::test::AbortTest&) {                                   \
            throw;                                                                     \
        } catch (const std::exception& mysqlwCaught) {                                 \
            ::mysqlw::test::reportFailure(                                             \
                __FILE__, __LINE__,                                                    \
                std::string("expected " #expression " not to throw, but it threw: ") + \
                    mysqlwCaught.what());                                              \
        } catch (...) {                                                                \
            ::mysqlw::test::reportFailure(__FILE__, __LINE__,                          \
                                          "expected " #expression                      \
                                          " not to throw, but it threw");              \
        }                                                                              \
    } while (false)

#define MYSQLW_SKIP(reason) throw ::mysqlw::test::SkipTest(reason)

#endif // MYSQLW_TESTS_TEST_HPP
