#include "../mc2hook/mc2hook/handlers/ServerDomain.h"
#include <cassert>
#include <cstring>
#include <iostream>

int main()
{
    using namespace ServerDomain;
    static_assert(FieldSize == 12, "patch field must remain bounded");
    struct Guarded
    {
        char before = 'B';
        char domain[FieldSize];
        char after = 'A';
    } guarded;
    auto check = [&](bool custom, const char* input, bool spynode,
                     bool expectedValid, const char* expected)
    {
        std::memset(guarded.domain, 'X', sizeof guarded.domain);
        assert(Select(custom, input, spynode, guarded.domain) == expectedValid);
        assert(std::strcmp(guarded.domain, expected) == 0);
        assert(guarded.before == 'B' && guarded.after == 'A');
        for (std::size_t i = std::strlen(expected); i < FieldSize; ++i)
            assert(guarded.domain[i] == '\0');
    };

    check(false, nullptr, false, true, "openspy.net");
    check(false, nullptr, true, true, "spynode.net");
    check(false, "nodespy.net", true, true, "spynode.net");
    check(true, "nodespy.net", false, true, "nodespy.net");
    check(true, "nodespy.net", true, true, "nodespy.net");
    check(true, "a.co", true, true, "a.co");
    check(true, "A-B.test", false, true, "A-B.test");

    for (const char* invalid : { "", "staging.spynode.net", "toolongx.net",
            "1.2.3.4", "123.456", "https://a.co", "a.co:80", "a.co/x",
            "a.co ", " a.co", "a..co", ".a.co", "a.co.", "-a.co", "a-.co",
            "a.-co", "a.co-", "a_c.co", "localhost", "a.\xc3\xa9" })
    {
        check(true, invalid, false, false, "bad.invalid");
        check(true, invalid, true, false, "bad.invalid");
    }
    check(true, nullptr, true, false, "bad.invalid");

    std::cout << "Server domain tests passed.\n";
}
