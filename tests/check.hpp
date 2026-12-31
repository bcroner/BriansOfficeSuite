#pragma once
// A test harness that also works in Release builds, where assert() is compiled out
#include <cmath>
#include <filesystem>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

struct TestCase {
    const char* name;
    std::function<void()> run;
};
std::vector<TestCase>& all_tests();
extern int g_failures;
std::filesystem::path temp_file(const std::string& name); // In a folder that is removed at the end

struct RegisterTest {
    RegisterTest(const char* name, std::function<void()> fn) { all_tests().push_back({name, std::move(fn)}); }
};

template <typename T>
std::string show(const T& v) {
    if constexpr (requires(std::ostream& o) { o << v; }) { std::ostringstream o; o.precision(17); o << v; return o.str(); }
    else return "(value)";
}

#define TEST(id) static void id(); static const RegisterTest reg_##id(#id, id); static void id()
#define CHECK(cond) do { if (!(cond)) { ++g_failures; std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK(" #cond ") failed\n"; } } while (false)
#define CHECK_EQ(a, b) do { const auto va = (a); const auto vb = (b); if (!(va == vb)) { ++g_failures; std::cerr << __FILE__ << ":" << __LINE__ << ": " #a "\n     is: " << show(va) << "\n  wants: " << show(vb) << "\n"; } } while (false)
