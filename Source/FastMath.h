// The functions the voice calls for every sample, as short polynomials that inline into the loop: no library calls, no
// branches, so Apple Silicon (FMA, NEON) and x86 keep several of them in flight. Within a few float roundings of the
// maths library over the ranges given (checked in tests/EngineTest.cpp); they also round alike on every platform.
#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#if defined (__SSE__) || defined (_M_X64)
 #include <xmmintrin.h>
#endif

namespace seedling::fast
{

// 2^x, x limited to -126 .. 126
inline float exp2 (float x)
{
    x = std::clamp (x, -126.0f, 126.0f);
    const int i = int (x + 1024.5f) - 1024;
    const float f = x - float (i); // -0.5 .. 0.5
    const float y = 1.0f + f * (0.693147206f + f * (0.240226469f + f * (0.0555032878f + f * (0.00961848897f + f * (0.00133999312f + f * 0.000153458075f)))));
    return y * std::bit_cast<float> (uint32_t (i + 127) << 23);
}

// sin (pi x), x in -0.5 .. 0.5
inline float sinPi (float x)
{
    const float u = x * x;
    return x * (3.14159265f + u * (-5.16771276f + u * (2.55016324f + u * (-0.59925133f + u * (0.08204648f - u * 0.00702216f)))));
}

// sin (2 pi p), p a phase in 0 .. 1
inline float sinTurn (float p)
{
    const float x = 0.5f - p, a = std::abs (x); // sin (2 pi p) = sin (2 pi x)
    return sinPi (std::copysign (std::min (2 * a, 1 - 2 * a), x));
}

// tan (pi x), x in 0 .. 0.45
inline float tanPi (float x) { return sinPi (x) / sinPi (0.5f - x); }

// rational fit, flat beyond +-7.9 where tanh is 1 in float
inline float tanh (float x)
{
    x = std::clamp (x, -7.90531110763549805f, 7.90531110763549805f);
    const float u = x * x;
    const float p = 4.89352455891786e-03f + u * (6.37261928875436e-04f + u * (1.48572235717979e-05f + u * (5.12229709037114e-08f
                  + u * (-8.60467152213735e-11f + u * (2.00018790482477e-13f + u * -2.76076847742355e-16f)))));
    const float q = 4.89352518554385e-03f + u * (2.26843463243900e-03f + u * (1.18534705686654e-04f + u * 1.19825839466702e-06f));
    return x * p / q;
}

// decaying envelopes and filters end in denormal numbers, which many processors compute far more slowly; while this
// object lives they count as zero on this thread (the plugin's audio callback has JUCE's ScopedNoDenormals)
class NoDenormals
{
public:
    NoDenormals() : before (get()) { set (before | bits); }
    ~NoDenormals() { set (before); }
    NoDenormals (const NoDenormals&) = delete;
    NoDenormals& operator= (const NoDenormals&) = delete;

private:
#if defined (__SSE__) || defined (_M_X64)
    static constexpr uint64_t bits = 0x8040; // flush to zero, denormals are zero
    static uint64_t get() { return _mm_getcsr(); }
    static void set (uint64_t v) { _mm_setcsr (static_cast<unsigned> (v)); }
#elif defined (__aarch64__) && (defined (__GNUC__) || defined (__clang__))
    static constexpr uint64_t bits = uint64_t (1) << 24; // FPCR.FZ
    static uint64_t get() { uint64_t v; __asm__ __volatile__ ("mrs %0, fpcr" : "=r" (v)); return v; }
    static void set (uint64_t v) { __asm__ __volatile__ ("msr fpcr, %0" : : "r" (v)); }
#else
    static constexpr uint64_t bits = 0;
    static uint64_t get() { return 0; }
    static void set (uint64_t) {}
#endif
    uint64_t before;
};

} // namespace seedling::fast
