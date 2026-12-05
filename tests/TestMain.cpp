#include "Test.hpp"

#include <cstdlib>
#include <cstring>

namespace mysqlw {
namespace test {
namespace {

/// State of the test that is currently running. Tests run one at a time, so a
/// plain pointer is enough; it is reset by a guard object so that an escaping
/// exception cannot leave it dangling.
struct RunningTest {
    int failures;
};

RunningTest* g_running = NULL;

struct ScopedRunningTest {
    explicit ScopedRunningTest(RunningTest* value) { g_running = value; }
    ~ScopedRunningTest() { g_running = NULL; }
};

/// True when MYSQLW_FAIL_ON_SKIP asks for a skipped test to count as a
/// failure. Continuous integration sets it: there, a suite that skips
/// everything because the database was not configured is a green run that
/// tested nothing, which is worse than a red one.
bool failOnSkip() {
    const char* value = std::getenv("MYSQLW_FAIL_ON_SKIP");
    if (value == NULL || value[0] == '\0') { return false; }
    return std::strcmp(value, "0") != 0;
}

bool matches(const TestCase& testCase, const std::vector<std::string>& filters) {
    if (filters.empty()) { return true; }
    const std::string full = testCase.suite + "." + testCase.name;
    for (std::size_t index = 0; index < filters.size(); ++index) {
        if (full.find(filters[index]) != std::string::npos) { return true; }
    }
    return false;
}

} // namespace

std::vector<TestCase>& registry() {
    // A function-local static, so that registration does not depend on the
    // order in which translation units run their static initialisers.
    static std::vector<TestCase> cases;
    return cases;
}

Registrar::Registrar(const char* suite, const char* name, TestFunction function) {
    TestCase testCase;
    testCase.suite = suite;
    testCase.name = name;
    testCase.function = function;
    registry().push_back(testCase);
}

void reportFailure(const char* file, int line, const std::string& text) {
    if (g_running != NULL) { ++g_running->failures; }
    std::cout << "    FAIL " << file << ":" << line << ": " << text << "\n";
}

int runAll(int argc, char** argv) {
    std::vector<std::string> filters;
    bool listOnly = false;
    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--list") == 0) {
            listOnly = true;
        } else if (std::strcmp(argv[index], "--help") == 0) {
            std::cout << "usage: " << argv[0] << " [--list] [filter ...]\n"
                      << "  A filter is matched as a substring against 'Suite.name'.\n";
            return 0;
        } else {
            filters.push_back(argv[index]);
        }
    }

    std::vector<TestCase>& cases = registry();

    if (listOnly) {
        for (std::size_t index = 0; index < cases.size(); ++index) {
            std::cout << cases[index].suite << "." << cases[index].name << "\n";
        }
        return 0;
    }

    std::size_t passed = 0;
    std::size_t skipped = 0;
    std::vector<std::string> failedNames;

    for (std::size_t index = 0; index < cases.size(); ++index) {
        const TestCase& testCase = cases[index];
        if (!matches(testCase, filters)) { continue; }

        const std::string full = testCase.suite + "." + testCase.name;
        std::cout << "[ RUN      ] " << full << std::endl;

        RunningTest running;
        running.failures = 0;
        std::string skipReason;
        bool wasSkipped = false;

        {
            ScopedRunningTest current(&running);
            try {
                testCase.function();
            } catch (const AbortTest&) {
                // The failure that caused the abort was already reported.
            } catch (const SkipTest& skip) {
                wasSkipped = true;
                skipReason = skip.reason;
            } catch (const std::exception& error) {
                reportFailure(__FILE__, __LINE__,
                              std::string("the test let an exception escape: ") + error.what());
            } catch (...) {
                reportFailure(__FILE__, __LINE__, "the test let a non-standard exception escape");
            }
        }

        if (wasSkipped && failOnSkip()) {
            failedNames.push_back(full);
            std::cout << "[  FAILED  ] " << full << " (skipped: " << skipReason
                      << "; MYSQLW_FAIL_ON_SKIP is set, so this counts as a failure)"
                      << std::endl;
        } else if (wasSkipped) {
            ++skipped;
            std::cout << "[     SKIP ] " << full << " (" << skipReason << ")" << std::endl;
        } else if (running.failures == 0) {
            ++passed;
            std::cout << "[       OK ] " << full << std::endl;
        } else {
            failedNames.push_back(full);
            std::cout << "[  FAILED  ] " << full << " (" << running.failures
                      << (running.failures == 1 ? " failure)" : " failures)") << std::endl;
        }
    }

    std::cout << "\n" << passed << " passed, " << failedNames.size() << " failed, " << skipped
              << " skipped" << std::endl;
    for (std::size_t index = 0; index < failedNames.size(); ++index) {
        std::cout << "  failed: " << failedNames[index] << std::endl;
    }
    return failedNames.empty() ? 0 : 1;
}

} // namespace test
} // namespace mysqlw

int main(int argc, char** argv) {
    return mysqlw::test::runAll(argc, argv);
}
