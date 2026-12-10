#include "harness.hpp"

#include <cstring>
#include <string>

namespace genesis_test {

std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

void register_test(const char* suite, const char* name, void (*fn)()) {
    registry().push_back(TestCase{suite, name, fn});
}

void fail(const char* file, int line, const std::string& message) {
    const char* base = std::strrchr(file, '/');
    const std::string location = std::string(base != nullptr ? base + 1 : file) + ":" + std::to_string(line);
    throw Failure{message + " [" + location + "]"};
}

int run_all(int argc, char** argv) {
    const std::string filter = argc > 1 ? argv[1] : "";
    int passed = 0;
    int failed = 0;
    std::vector<std::string> failures;
    for (const auto& test : registry()) {
        const std::string full = std::string(test.suite) + "." + test.name;
        if (!filter.empty() && full.rfind(filter, 0) != 0) {
            continue;
        }
        try {
            test.fn();
            ++passed;
            std::printf("  ok   %s\n", full.c_str());
        } catch (const Failure& failure) {
            ++failed;
            std::printf("  FAIL %s\n       %s\n", full.c_str(), failure.message.c_str());
            failures.push_back(full + ": " + failure.message);
        } catch (const std::exception& exception) {
            ++failed;
            std::printf("  FAIL %s\n       unexpected exception: %s\n", full.c_str(), exception.what());
            failures.push_back(full + ": unexpected exception");
        } catch (...) {
            ++failed;
            std::printf("  FAIL %s\n       unexpected non-standard exception\n", full.c_str());
            failures.push_back(full + ": unexpected non-standard exception");
        }
    }
    std::printf("\n%d passed, %d failed", passed, failed);
    if (!filter.empty()) {
        std::printf(" (filter: %s)", filter.c_str());
    }
    std::printf("\n");
    return failed == 0 ? 0 : 1;
}

}  // namespace genesis_test

int main(int argc, char** argv) { return genesis_test::run_all(argc, argv); }
