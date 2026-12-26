#pragma once

#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace test
{
inline std::string describe(const std::string& value)
{
    return "'" + value + "'";
}

template <typename T>
std::string describe(const T& value)
{
    std::ostringstream out;
    out << value;
    return out.str();
}

template <typename T>
std::string describe(const std::vector<T>& values)
{
    std::ostringstream out;
    out << "{ ";
    bool first = true;
    for (const T& value : values)
    {
        if (!first) out << ", ";
        first = false;
        out << describe(value);
    }
    out << " }";
    return out.str();
}

struct TestCase
{
    std::string name;
    void (*fn)();
};

inline std::vector<TestCase>& registry()
{
    static std::vector<TestCase> cases;
    return cases;
}

inline int& failureCount()
{
    static int failures = 0;
    return failures;
}

struct Registrar
{
    Registrar(const char* name, void (*fn)())
    {
        registry().push_back({ name, fn });
    }
};

inline void reportFailure(const char* file, int line, const std::string& message)
{
    failureCount()++;
    std::cerr << file << ":" << line << ": " << message << '\n';
}
}

#define TEST_CASE(name) \
    static void name(); \
    static ::test::Registrar test_reg_##name(#name, name); \
    static void name()

#define CHECK(condition) \
    do { \
        if (!(condition)) \
            ::test::reportFailure(__FILE__, __LINE__, \
                std::string("CHECK failed: ") + #condition); \
    } while (false)

#define REQUIRE(condition) \
    do { \
        if (!(condition)) { \
            ::test::reportFailure(__FILE__, __LINE__, \
                std::string("REQUIRE failed: ") + #condition); \
            return; \
        } \
    } while (false)

#define CHECK_EQ(actual, expected) \
    do { \
        const auto& a = (actual); \
        const auto& b = (expected); \
        if (!(a == b)) { \
            ::test::reportFailure(__FILE__, __LINE__, \
                std::string("CHECK_EQ failed: ") + #actual " == " #expected \
                + " (got " + ::test::describe(a) \
                + ", expected " + ::test::describe(b) + ")"); \
        } \
    } while (false)
