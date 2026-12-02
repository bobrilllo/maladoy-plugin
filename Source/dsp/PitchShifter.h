#pragma once
// Питч-шифтер на линии задержки с двумя "головками" чтения.
// Скорость чтения = ratio, поэтому задержка меняется на (1 - ratio) за сэмпл.
// Когда головка выходит за допустимый диапазон, вторая головка ставится на
// расстояние, КРАТНОЕ периоду основного тона, и делается кроссфейд —
// сигналы при этом в фазе, поэтому склейка почти не слышна (идея PSOLA).

#include <vector>
#include <cmath>
#include <algorithm>

namespace mp
{
class PitchShifter
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        int n = 1;
        while (n < (int) (sr * 0.25)) n <<= 1;
        buffer.assign ((size_t) n, 0.0f);
        mask = n - 1;
        writePos = 0;

        xfadeLen = std::max (16, (int) std::round (sr * 0.006));
        loTrig   = minSafe + 1.6 * xfadeLen;
        span     = sr * 0.020;                      // > максимального периода (1/65 Гц ≈ 15 мс)
        hiTrig   = loTrig + span;
        center   = 0.5 * (loTrig + hiTrig);

        delay[0] = delay[1] = center;
        active = 0;
        fading = false;
        fadePos = 0;
        sinceRecentre = 0;
    }

    // Номинальная задержка (для компенсации задержки в DAW)
    int getLatency() const noexcept { return (int) std::round (center); }

    // ratio — во сколько раз поднять частоту (2.0 = +12 полутонов)
    // periodSamples — период основного тона ВХОДА (0, если тон не определён)
    inline float process (float x, float ratio, float periodSamples) noexcept
    {
        buffer[(size_t) writePos] = x;

        ratio = std::clamp (ratio, 0.25f, 2.5f);
        const double rate = 1.0 - (double) ratio;
        delay[0] += rate;
        delay[1] += rate;

        if (! fading)
        {
            const double d = delay[active];
            const bool voiced = periodSamples > 16.0f;
            const double P = voiced ? (double) periodSamples : sr * 0.010;

            if ((d < loTrig && rate < 0.0) || (d > hiTrig && rate > 0.0))
            {
                startJump (P, rate);
            }
            else if (voiced && std::abs (rate) < 0.002 && std::abs (d - center) > P * 0.75
                     && ++sinceRecentre > (int) (sr * 0.1))
            {
                // тон стоит на месте, но задержка уехала от центра —
                // аккуратно возвращаемся (держим латентность стабильной)
                startJump (P, rate);
            }
        }

        float y;
        if (fading)
        {
            const float t = (float) fadePos / (float) xfadeLen;
            const float g = 0.5f - 0.5f * std::cos (3.14159265f * t);
            y = read (delay[active]) * (1.0f - g) + read (delay[1 - active]) * g;

            if (++fadePos >= xfadeLen)
            {
                active = 1 - active;
                fading = false;
            }
        }
        else
        {
            y = read (delay[active]);
        }

        writePos = (writePos + 1) & mask;
        return y;
    }

private:
    void startJump (double P, double rate) noexcept
    {
        const double d = delay[active];
        double n = std::round ((center - d) / P);
        if (n == 0.0)
            n = rate < 0.0 ? 1.0 : (rate > 0.0 ? -1.0 : 0.0);
        if (n == 0.0)
            return;

        double nd = d + n * P;
        for (int guard = 0; nd < loTrig && guard < 8; ++guard) nd += P;
        for (int guard = 0; nd > hiTrig && guard < 8; ++guard) nd -= P;
        nd = std::clamp (nd, loTrig, hiTrig);

        delay[1 - active] = nd;
        fading = true;
        fadePos = 0;
        sinceRecentre = 0;
    }

    // Кубическая интерполяция (Hermite)
    inline float read (double d) const noexcept
    {
        double pos = (double) writePos - d;
        const double fl = std::floor (pos);
        const float f = (float) (pos - fl);
        const int i = (int) fl;
        const float xm1 = buffer[(size_t) ((i - 1) & mask)];
        const float x0  = buffer[(size_t) ((i)     & mask)];
        const float x1  = buffer[(size_t) ((i + 1) & mask)];
        const float x2  = buffer[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

    static constexpr double minSafe = 4.0;

    double sr = 44100.0;
    std::vector<float> buffer;
    int mask = 0, writePos = 0;

    int xfadeLen = 256;
    double loTrig = 0, hiTrig = 0, span = 0, center = 0;
    double delay[2] { 0, 0 };
    int active = 0;
    bool fading = false;
    int fadePos = 0;
    int sinceRecentre = 0;
};
} // namespace mp
