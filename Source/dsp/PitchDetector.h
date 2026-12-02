#pragma once
// Детектор высоты тона по алгоритму YIN (de Cheveigné & Kawahara, 2002).
// Работает на прореженном сигнале (~22-24 кГц) — так в разы дешевле по CPU.

#include "Biquad.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace mp
{
class PitchDetector
{
public:
    void prepare (double sampleRate)
    {
        sr  = sampleRate;
        factor = std::max (1, (int) std::round (sampleRate / 24000.0));
        dsr = sampleRate / factor;

        window = (int) std::round (dsr * 0.022);        // ~22 мс окно интеграции
        tauMin = (int) std::floor (dsr / maxHz);
        tauMax = (int) std::ceil  (dsr / minHz);
        size   = window + tauMax + 2;
        hop    = std::max (32, window / 4);

        ring.assign ((size_t) size, 0.0f);
        lin.assign  ((size_t) size, 0.0f);
        diff.assign ((size_t) tauMax + 2, 0.0f);

        antiAlias.setLowPass (sr, std::min (2200.0, dsr * 0.45), 0.7071);
        antiAlias.reset();

        writePos = 0; decim = 0; hopCount = 0;
        f0 = 0.0f; voiced = false; confidence = 0.0f;
    }

    // Возвращает true, когда появился новый результат анализа.
    bool push (float x) noexcept
    {
        const float y = antiAlias.process (x);
        if (++decim < factor)
            return false;               // берём каждый factor-й сэмпл
        decim = 0;

        ring[(size_t) writePos] = y;
        if (++writePos >= size) writePos = 0;

        if (++hopCount >= hop)
        {
            hopCount = 0;
            analyse();
            return true;
        }
        return false;
    }

    bool  isVoiced() const noexcept       { return voiced; }
    float getFrequency() const noexcept   { return f0; }           // Гц
    float getPeriodSamples() const noexcept                         // в сэмплах ИСХОДНОЙ частоты
    {
        return f0 > 0.0f ? (float) (sr / f0) : 0.0f;
    }
    float getConfidence() const noexcept  { return confidence; }
    // Задержка анализа относительно входа (центр окна), в исходных сэмплах
    int   getAnalysisLatency() const noexcept { return (window / 2 + hop / 2) * factor; }

    void setGateDb (float db) noexcept { gate = dbToGain (db); }

private:
    void analyse() noexcept
    {
        // разворачиваем кольцевой буфер в линейный
        int idx = writePos;
        double energy = 0.0;
        for (int i = 0; i < size; ++i)
        {
            lin[(size_t) i] = ring[(size_t) idx];
            if (++idx >= size) idx = 0;
        }
        for (int i = size - window; i < size; ++i)
            energy += (double) lin[(size_t) i] * lin[(size_t) i];

        const float rms = (float) std::sqrt (energy / window);
        if (rms < gate)
        {
            setUnvoiced();
            return;
        }

        // Разностная функция. Окно берём в самом конце буфера (самые свежие данные):
        // x[j] = lin[start + j], сравниваем с x[j - tau] (в прошлое).
        const int start = size - window;
        diff[0] = 1.0f;
        double running = 0.0;
        int found = -1;

        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double sum = 0.0;
            const float* a = lin.data() + start;
            const float* b = lin.data() + start - tau;
            for (int j = 0; j < window; ++j)
            {
                const float d = a[j] - b[j];
                sum += (double) d * d;
            }
            running += sum;
            diff[(size_t) tau] = running > 0.0 ? (float) (sum * tau / running) : 1.0f;
        }

        for (int tau = std::max (2, tauMin); tau < tauMax; ++tau)
        {
            if (diff[(size_t) tau] < threshold)
            {
                while (tau + 1 < tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau])
                    ++tau;
                found = tau;
                break;
            }
        }

        if (found < 0)
        {
            setUnvoiced();
            return;
        }

        // параболическая интерполяция минимума
        const float s0 = diff[(size_t) found - 1], s1 = diff[(size_t) found], s2 = diff[(size_t) found + 1];
        const float denom = s0 + s2 - 2.0f * s1;
        float betterTau = (float) found;
        if (std::abs (denom) > 1.0e-9f)
            betterTau += 0.5f * (s0 - s2) / denom;

        const float freq = (float) (dsr / betterTau);
        if (freq < minHz || freq > maxHz)
        {
            setUnvoiced();
            return;
        }

        f0 = freq;
        confidence = 1.0f - s1;
        voiced = true;
        unvoicedCount = 0;
    }

    void setUnvoiced() noexcept
    {
        // небольшой "hold", чтобы не дёргаться на коротких провалах
        if (++unvoicedCount > 2)
        {
            voiced = false;
            confidence = 0.0f;
        }
    }

    static constexpr float minHz = 65.0f, maxHz = 1050.0f, threshold = 0.15f;

    double sr = 44100.0, dsr = 22050.0;
    int window = 0, tauMin = 0, tauMax = 0, size = 0, hop = 0;
    int factor = 2;
    int writePos = 0, decim = 0, hopCount = 0, unvoicedCount = 0;
    float gate = 0.003f;       // ~ -50 dBFS
    std::vector<float> ring, lin, diff;
    Biquad antiAlias;

    float f0 = 0.0f, confidence = 0.0f;
    bool voiced = false;
};
} // namespace mp
