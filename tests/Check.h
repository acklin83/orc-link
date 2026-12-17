#pragma once
// A test's checks: each prints ok or FAIL; main returns the number of FAILs.
#include <cstdio>
#include <string>

namespace orclink::test {
inline int& failures() { static int n = 0; return n; }
inline void check(bool cond, const std::string& what)
{
    std::printf("%s  %s\n", cond ? "ok  " : "FAIL", what.c_str());
    if (!cond) ++failures();
}
inline void same(const std::string& got, const std::string& want, const std::string& what)
{
    check(got == want, what + (got == want ? std::string() : "\n        got:  " + got + "\n        want: " + want));
}
inline int finish()
{
    std::printf("%d FAIL\n", failures());
    return failures() == 0 ? 0 : 1;
}
} // namespace orclink::test
