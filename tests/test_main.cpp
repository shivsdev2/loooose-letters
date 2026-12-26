#include "test_framework.hpp"

#include <exception>

int main()
{
    int passed = 0;
    int failed = 0;

    for (const test::TestCase& tc : test::registry())
    {
        int before = test::failureCount();
        try
        {
            tc.fn();
        }
        catch (const std::exception& e)
        {
            test::reportFailure(__FILE__, __LINE__, tc.name + " threw: " + e.what());
        }

        if (test::failureCount() == before)
        {
            std::cout << "[PASS] " << tc.name << '\n';
            passed++;
        }
        else
        {
            std::cout << "[FAIL] " << tc.name << '\n';
            failed++;
        }
    }

    std::cout << "\n" << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
