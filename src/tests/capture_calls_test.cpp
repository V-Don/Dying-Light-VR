// capture_calls_test.cpp - the 10 s video and the pictures get their eye images from ONE place (loadscreen.cpp CaptureBeforeRelease). The merge of upstream
// 1.2.6 dropped those two calls without a conflict and both features were dead in V1.3 ("no finished image came for 5 s"). This reads the sources.
// Run from src/tests (run_tests_par.py does).
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static std::string Read(const char* p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static int Count(const std::string& t, const char* what) { int n = 0; for (size_t at = t.find(what); at != std::string::npos; at = t.find(what, at + 1)) { ++n; } return n; }

int main()
{
    const std::string load = Read("../ovr2xr/loadscreen.cpp"), submit = Read("../ovr2xr/ovr2xr.cpp");
    CHECK(!load.empty() && !submit.empty());
    const size_t fn = load.find("void CaptureBeforeRelease("), clip = load.find("ClipImage(reinterpret_cast", fn), shot = load.find("ShotImage(reinterpret_cast", fn),
                 gate = load.find("if (!g_st.loading", fn);
    CHECK(fn != std::string::npos && clip != std::string::npos && shot != std::string::npos && gate != std::string::npos);
    CHECK(clip < gate && shot < gate);                                  // before the return that leaves when nothing is loading
    CHECK(Count(submit, "loadscreen::CaptureBeforeRelease(") >= 4);     // every way an eye image is released
    std::printf("capture_calls: %d failed\n", g_fail);
    return g_fail ? 1 : 0;
}
