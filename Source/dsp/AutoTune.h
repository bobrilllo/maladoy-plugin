#pragma once
// Автотюн: детектор тона + квантование к нотам гаммы + питч-шифтер.
// retune = 0 мс  -> жёсткий "роботизированный" тюн (ступеньки между нотами)
// retune ~ 20-60 -> мягкая коррекция, голос "липнет" к нотам

#include "PitchDetector.h"
#include "PitchShifter.h"
#include <array>
#include <atomic>

namespace mp
{
enum class Scale { Major = 0, Minor, HarmonicMinor, MinorPentatonic, Chromatic };

class AutoTune
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        detector.prepare (sr);
        shifter.prepare (sr);
        correction = targetCorrection = 0.0f;
        currentTarget = -1;
        lastPeriod = 0.0f;
    }

    int getLatency() const noexcept { return shifter.getLatency(); }

    void setParams (int keyIndex, Scale scale, float retuneMs, float amount01, float pitchSemis) noexcept
    {
        if (keyIndex != key || scale != sc)
        {
            key = keyIndex; sc = scale;
            buildScale();
            currentTarget = -1;
        }
        retuneCoeff = timeCoeff (sr, retuneMs);
        amount = amount01;
        pitch = pitchSemis;
    }

    inline float process (float x) noexcept
    {
        if (detector.push (x))
            onNewPitch();

        correction += (targetCorrection - correction) * retuneCoeff;

        // шифтер работает всегда (даже при нулевой коррекции),
        // чтобы задержка сигнала была постоянной и DAW могла её компенсировать
        const float semis = correction * amount + pitch;
        const float ratio = std::exp2 (semis / 12.0f);
        return shifter.process (x, ratio, detector.isVoiced() ? lastPeriod : 0.0f);
    }

    // для индикатора в интерфейсе
    float getDetectedMidi() const noexcept { return detectedMidi.load(); }
    int   getTargetMidi() const noexcept   { return targetMidi.load(); }

private:
    void buildScale() noexcept
    {
        static const int major[]  = { 0, 2, 4, 5, 7, 9, 11 };
        static const int minor[]  = { 0, 2, 3, 5, 7, 8, 10 };
        static const int hminor[] = { 0, 2, 3, 5, 7, 8, 11 };
        static const int pent[]   = { 0, 3, 5, 7, 10 };

        allowed.fill (false);
        auto add = [this] (const int* steps, int n)
        {
            for (int i = 0; i < n; ++i)
                allowed[(size_t) ((steps[i] + key) % 12)] = true;
        };

        switch (sc)
        {
            case Scale::Major:           add (major, 7);  break;
            case Scale::Minor:           add (minor, 7);  break;
            case Scale::HarmonicMinor:   add (hminor, 7); break;
            case Scale::MinorPentatonic: add (pent, 5);   break;
            case Scale::Chromatic:       allowed.fill (true); break;
        }
    }

    int nearestAllowed (float midi) const noexcept
    {
        const int base = (int) std::round (midi);
        int best = base;
        float bestDist = 1.0e9f;
        for (int off = -6; off <= 6; ++off)
        {
            const int n = base + off;
            if (! allowed[(size_t) (((n % 12) + 12) % 12)])
                continue;
            const float dist = std::abs (midi - (float) n);
            if (dist < bestDist) { bestDist = dist; best = n; }
        }
        return best;
    }

    void onNewPitch() noexcept
    {
        if (! detector.isVoiced())
        {
            // на согласных/паузах плавно отпускаем коррекцию
            targetCorrection = 0.0f;
            currentTarget = -1;
            detectedMidi.store (-1.0f);
            targetMidi.store (-1);
            return;
        }

        lastPeriod = detector.getPeriodSamples();
        const float midi = 69.0f + 12.0f * std::log2 (detector.getFrequency() / 440.0f);
        const int nearest = nearestAllowed (midi);

        // гистерезис: не перескакиваем на соседнюю ноту из-за мелкого дрожания
        if (currentTarget < 0
            || std::abs (midi - (float) currentTarget) > std::abs (midi - (float) nearest) + hysteresis)
            currentTarget = nearest;

        targetCorrection = (float) currentTarget - midi;
        detectedMidi.store (midi);
        targetMidi.store (currentTarget);
    }

    static constexpr float hysteresis = 0.12f;

    double sr = 44100.0;
    PitchDetector detector;
    PitchShifter shifter;

    std::array<bool, 12> allowed {};
    int key = -1;
    Scale sc = Scale::Chromatic;

    float retuneCoeff = 1.0f, amount = 1.0f, pitch = 0.0f;
    float correction = 0.0f, targetCorrection = 0.0f, lastPeriod = 0.0f;
    int currentTarget = -1;

    std::atomic<float> detectedMidi { -1.0f };
    std::atomic<int>   targetMidi { -1 };
};
} // namespace mp
