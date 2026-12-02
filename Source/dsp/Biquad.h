#pragma once
// Простой биквад-фильтр (формулы RBJ Audio EQ Cookbook).
// Без зависимостей от JUCE, чтобы DSP можно было тестировать отдельно.

#include <cmath>

namespace mp
{
constexpr double kPi = 3.14159265358979323846;

class Biquad
{
public:
    void reset() noexcept { z1 = z2 = 0.0; }

    void setHighPass (double sr, double f, double q = 0.7071)
    {
        const double w = 2.0 * kPi * clampF (f, sr) / sr, c = std::cos (w), a = std::sin (w) / (2.0 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a);
    }

    void setLowPass (double sr, double f, double q = 0.7071)
    {
        const double w = 2.0 * kPi * clampF (f, sr) / sr, c = std::cos (w), a = std::sin (w) / (2.0 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + a, -2 * c, 1 - a);
    }

    void setBandPass (double sr, double f, double q)
    {
        const double w = 2.0 * kPi * clampF (f, sr) / sr, c = std::cos (w), a = std::sin (w) / (2.0 * q);
        set (a, 0, -a, 1 + a, -2 * c, 1 - a);
    }

    void setPeak (double sr, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * clampF (f, sr) / sr, c = std::cos (w), a = std::sin (w) / (2.0 * q);
        set (1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A);
    }

    void setHighShelf (double sr, double f, double gainDb, double slope = 1.0)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * clampF (f, sr) / sr, c = std::cos (w), s = std::sin (w);
        const double a = s / 2.0 * std::sqrt ((A + 1 / A) * (1 / slope - 1) + 2);
        const double sq = 2 * std::sqrt (A) * a;
        set (A * ((A + 1) + (A - 1) * c + sq),
             -2 * A * ((A - 1) + (A + 1) * c),
             A * ((A + 1) + (A - 1) * c - sq),
             (A + 1) - (A - 1) * c + sq,
             2 * ((A - 1) - (A + 1) * c),
             (A + 1) - (A - 1) * c - sq);
    }

    inline float process (float xIn) noexcept
    {
        const double x = xIn;
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }

private:
    static double clampF (double f, double sr) { return f < 10.0 ? 10.0 : (f > sr * 0.45 ? sr * 0.45 : f); }

    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2)
    {
        b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0;
        a1 = na1 / na0; a2 = na2 / na0;
    }

    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;
};

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (g > 1.0e-9f ? g : 1.0e-9f); }

// Коэффициент однополюсного сглаживания для заданного времени (мс)
inline float timeCoeff (double sr, double ms) noexcept
{
    if (ms <= 0.0) return 1.0f;
    return (float) (1.0 - std::exp (-1.0 / (sr * ms * 0.001)));
}
} // namespace mp
