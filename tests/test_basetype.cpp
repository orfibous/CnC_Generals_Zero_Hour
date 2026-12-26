// Standalone C++17 foundation tests. Use either game's Libraries/Include path.
#include "Lib/BaseType.h"
#include <algorithm>
#include <cfenv>
#include <climits>
#include <cstring>
#include <iostream>
#include <type_traits>

static_assert(sizeof(Int) == 4 && sizeof(UnsignedInt) == 4);
static_assert(sizeof(Short) == 2 && sizeof(UnsignedShort) == 2);
static_assert(sizeof(Int64) == 8 && sizeof(UnsignedInt64) == 8);
static_assert(sizeof(Real) == 4);
static_assert(std::is_same<decltype(fast_float2long_round(0.f)), Int>::value);

static int failures = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (false)

static bool near(float actual, float expected)
{
    return std::fabs(actual - expected) < 0.0001f;
}

static void test_geometry()
{
    Coord2D v{3.f, 4.f};
    CHECK(near(v.length(), 5.f));
    v.normalize();
    CHECK(near(v.x, .6f) && near(v.y, .8f));
    Coord2D zero{0.f, 0.f};
    zero.normalize();
    CHECK(zero.x == 0.f && zero.y == 0.f);
    Coord3D a{1.f, 0.f, 0.f}, b{0.f, 1.f, 0.f}, cross{};
    Coord3D::crossProduct(&a, &b, &cross);
    CHECK(cross.x == 0.f && cross.y == 0.f && cross.z == 1.f);
    Coord3D c{2.f, 3.f, 6.f};
    CHECK(c.lengthSqr() == 49.f && near(c.length(), 7.f));
    c.normalize();
    CHECK(near(c.length(), 1.f));
    c.zero();
    CHECK(c.length() == 0.f);
    RealRange range{1.f, 2.f}, other{-3.f, 5.f}, inner{-1.f, 4.f};
    range.combine(other);
    range.combine(inner);
    CHECK(range.lo == -3.f && range.hi == 5.f);
    CHECK(clamp(0, -1, 2) == 0 && clamp(0, 1, 2) == 1 && clamp(0, 3, 2) == 2);
    CHECK(sqr(-3) == 9 && sqr(1.5f) == 2.25f);
    CHECK(sign(-3) == -1 && sign(0) == 0 && sign(2) == 1 && sign(-0.f) == 0);
    CHECK(near(rad2deg(PI), 180.f) && near(deg2rad(180.f), PI));
    CHECK(std::min(1, 2) == 1 && std::max(1, 2) == 2);
}

static void test_conversions()
{
    struct Sample { float value; Int truncation, floor, ceil, nearest; };
    const Sample samples[] = {
        {0.f, 0, 0, 0, 0}, {-0.f, 0, 0, 0, 0},
        {-2.f, -2, -2, -2, -2}, {-1.f, -1, -1, -1, -1},
        {1.f, 1, 1, 1, 1}, {2.f, 2, 2, 2, 2},
        {1.2f, 1, 1, 2, 1}, {1.8f, 1, 1, 2, 2},
        {-1.2f, -1, -2, -1, -1}, {-1.8f, -1, -2, -1, -2},
        {.5f, 0, 0, 1, 0}, {1.5f, 1, 1, 2, 2}, {2.5f, 2, 2, 3, 2},
        {-.5f, 0, -1, 0, 0}, {-1.5f, -1, -2, -1, -2}, {-2.5f, -2, -3, -2, -2},
        {100000.75f, 100000, 100000, 100001, 100001},
        {-100000.75f, -100000, -100001, -100000, -100001}
    };
    const int original = std::fegetround();
    CHECK(std::fesetround(FE_TONEAREST) == 0);
    for (const Sample& sample : samples) {
        CHECK(fast_float2long_round(sample.value) == sample.nearest);
        CHECK(REAL_TO_INT(sample.value) == sample.truncation);
        CHECK(REAL_TO_INT_FLOOR(sample.value) == sample.floor);
        CHECK(REAL_TO_INT_CEIL(sample.value) == sample.ceil);
#ifdef FAST_REAL_TRUNC // Zero Hour exposes these helpers; base Generals does not.
        CHECK(fast_float_trunc(sample.value) == sample.truncation);
        CHECK(fast_float_floor(sample.value) == sample.floor);
        CHECK(fast_float_ceil(sample.value) == sample.ceil);
        if (sample.value == 0.f) {
            CHECK(std::signbit(fast_float_trunc(sample.value)) == std::signbit(sample.value));
            CHECK(std::signbit(fast_float_floor(sample.value)) == std::signbit(sample.value));
            CHECK(std::signbit(fast_float_ceil(sample.value)) == std::signbit(sample.value));
        }
#endif
    }
    for (int mode : {FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO}) {
        CHECK(std::fesetround(mode) == 0);
        for (const Sample& sample : samples) {
            const Int expected = mode == FE_DOWNWARD ? sample.floor :
                                 mode == FE_UPWARD ? sample.ceil : sample.truncation;
            CHECK(fast_float2long_round(sample.value) == expected);
            CHECK(REAL_TO_INT(sample.value) == sample.truncation);
            CHECK(REAL_TO_INT_FLOOR(sample.value) == sample.floor);
            CHECK(REAL_TO_INT_CEIL(sample.value) == sample.ceil);
        }
    }
    CHECK(std::fesetround(original) == 0);
}

static void test_platform()
{
    CHECK(stricmp("Alpha", "aLPHa") == 0 && stricmp("a", "B") < 0);
    CHECK(strnicmp("ABCx", "abCy", 3) == 0 && strnicmp("ABCx", "abCy", 4) < 0);
    char buffer[64];
    for (int value : {0, -1, INT_MIN, INT_MAX}) {
        CHECK(itoa(value, buffer, 10) == buffer);
        CHECK(std::strcmp(buffer, std::to_string(value).c_str()) == 0);
        CHECK(_itoa(value, buffer, 10) == buffer);
        CHECK(std::strcmp(buffer, std::to_string(value).c_str()) == 0);
    }
    CHECK(std::strcmp(itoa(255, buffer, 16), "ff") == 0);
    CHECK(std::strcmp(_itoa(-1, buffer, 16), "ffffffff") == 0);
    char text[] = "AbC123";
    CHECK(strlwr(text) == text && std::strcmp(text, "abc123") == 0);
    CHECK(strupr(text) == text && std::strcmp(text, "ABC123") == 0);
    unsigned char bytes[16];
    std::memset(bytes, 0xff, sizeof(bytes));
    ZeroMemory(bytes, sizeof(bytes));
    CHECK(std::all_of(std::begin(bytes), std::end(bytes), [](unsigned char b) { return b == 0; }));
    const auto milliseconds = PlatformGetTimeMs();
    const auto microseconds = PlatformGetTimeUs();
    const auto counter = PlatformGetPerfCounter();
    const auto frequency = PlatformGetPerfFrequency();
    CHECK(frequency == 1000000000LL);
    CHECK(microseconds / 1000 >= milliseconds);
    CHECK(counter >= 0 && static_cast<uint64_t>(counter / 1000) >= microseconds);
    CHECK(PlatformGetTimeMs() >= milliseconds);
    CHECK(PlatformGetTimeUs() >= microseconds);
    CHECK(PlatformGetPerfCounter() >= counter);
}

int main()
{
    test_geometry();
    test_conversions();
    test_platform();
    if (failures) std::cerr << failures << " checks failed\n";
    return failures ? 1 : 0;
}
