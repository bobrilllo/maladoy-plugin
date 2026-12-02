#pragma once
// Набор вокальных эффектов: компрессор, де-эссер, сатурация, дублер,
// пинг-понг дилей и ревер (Freeverb). Чистый C++ без JUCE.

#include "Biquad.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace mp
{
//==============================================================================
class Compressor
{
public:
    void prepare (double sampleRate) { sr = sampleRate; env = 0.0f; setTimes (4.0f, 90.0f); }

    void setTimes (float attackMs, float releaseMs)
    {
        att = timeCoeff (sr, attackMs);
        rel = timeCoeff (sr, releaseMs);
    }

    void setParams (float thresholdDb, float ratio, float makeupDb, float kneeDb = 6.0f)
    {
        thr = thresholdDb; rat = std::max (1.0f, ratio); knee = kneeDb; makeup = dbToGain (makeupDb);
    }

    inline float process (float x) noexcept
    {
        const float lvl = std::abs (x);
        env += (lvl - env) * (lvl > env ? att : rel);

        const float inDb = gainToDb (env);
        const float over = inDb - thr;
        float grDb = 0.0f;
        if (over > knee * 0.5f)
            grDb = over * (1.0f - 1.0f / rat);
        else if (over > -knee * 0.5f)
        {
            const float k = over + knee * 0.5f;
            grDb = (1.0f - 1.0f / rat) * k * k / (2.0f * knee);
        }
        lastGr = grDb;
        return x * dbToGain (-grDb) * makeup;
    }

    float getGainReductionDb() const noexcept { return lastGr; }

private:
    double sr = 44100.0;
    float env = 0.0f, att = 0.0f, rel = 0.0f;
    float thr = -18.0f, rat = 4.0f, knee = 6.0f, makeup = 1.0f, lastGr = 0.0f;
};

//==============================================================================
// Де-эссер: давит только верхнюю полосу, когда в районе 6-8 кГц много энергии
class DeEsser
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        detect.setBandPass (sr, 7000.0, 1.2);
        split.setHighPass (sr, 4500.0, 0.7071);
        detect.reset(); split.reset();
        env = 0.0f;
        att = timeCoeff (sr, 1.0);
        rel = timeCoeff (sr, 60.0);
    }

    void setAmount (float amount01) noexcept
    {
        enabled = amount01 > 0.001f;
        thresholdDb = -12.0f - 30.0f * amount01;   // чем больше amount, тем ниже порог
    }

    inline float process (float x) noexcept
    {
        if (! enabled) return x;

        const float sc = std::abs (detect.process (x));
        env += (sc - env) * (sc > env ? att : rel);

        const float over = gainToDb (env) - thresholdDb;
        const float grDb = over > 0.0f ? std::min (over * 0.75f, 18.0f) : 0.0f;

        const float high = split.process (x);
        const float low  = x - high;
        return low + high * dbToGain (-grDb);
    }

private:
    double sr = 44100.0;
    Biquad detect, split;
    float env = 0.0f, att = 0.0f, rel = 0.0f, thresholdDb = -30.0f;
    bool enabled = true;
};

//==============================================================================
// Мягкое ограничение (tanh) — добавляет "грязь"/плотность
class Saturator
{
public:
    void prepare (double sampleRate)
    {
        tone.setLowPass (sampleRate, 12000.0, 0.7071);
        tone.reset();
        dcBlock.setHighPass (sampleRate, 15.0, 0.7071);   // асимметрия даёт DC — убираем
        dcBlock.reset();
    }

    void setParams (float driveDb, float mix01) noexcept
    {
        drive = dbToGain (driveDb);
        mix = mix01;
    }

    inline float process (float x) noexcept
    {
        if (mix <= 0.0f) return x;
        // лёгкая асимметрия даёт чётные гармоники ("ламповость")
        const float d = drive * x;
        const float wet = dcBlock.process (tone.process (std::tanh (d + 0.1f * d * d * (d > 0 ? 1.0f : 0.0f)) / drive));
        return x + (wet - x) * mix;
    }

private:
    Biquad tone, dcBlock;
    float drive = 1.0f, mix = 0.0f;
};

//==============================================================================
// Простая модулируемая линия задержки
class ModDelayLine
{
public:
    void prepare (int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 8) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1;
        w = 0;
    }

    inline void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }

    // задержка в сэмплах относительно последнего записанного сэмпла
    inline float read (float d) const noexcept
    {
        const float pos = (float) (w - 1) - d;
        const float fl = std::floor (pos);
        const float f = pos - fl;
        const int i = (int) fl;
        const float a = buf[(size_t) (i & mask)];
        const float b = buf[(size_t) ((i + 1) & mask)];
        return a + (b - a) * f;
    }

private:
    std::vector<float> buf;
    int mask = 0, w = 0;
};

//==============================================================================
// Дублер: два коротких "дабла" с плавающей задержкой, разведены влево/вправо
class Doubler
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        lineL.prepare ((int) (sr * 0.05));
        lineR.prepare ((int) (sr * 0.05));
        phaseL = 0.0; phaseR = 0.37;
        hp.setHighPass (sr, 180.0); hp.reset();
    }

    void setAmount (float amount01) noexcept { amount = amount01; }

    inline void process (float x, float& outL, float& outR) noexcept
    {
        const float in = hp.process (x);
        lineL.push (in);
        lineR.push (in);

        phaseL += 0.31 / sr; if (phaseL >= 1.0) phaseL -= 1.0;
        phaseR += 0.43 / sr; if (phaseR >= 1.0) phaseR -= 1.0;

        const float dL = (float) (sr * (0.013 + 0.0018 * std::sin (2.0 * kPi * phaseL)));
        const float dR = (float) (sr * (0.021 + 0.0022 * std::sin (2.0 * kPi * phaseR)));

        const float vL = lineL.read (dL);
        const float vR = lineR.read (dR);

        outL = x + amount * 0.8f * vL;
        outR = x + amount * 0.8f * vR;
    }

private:
    double sr = 44100.0;
    ModDelayLine lineL, lineR;
    double phaseL = 0.0, phaseR = 0.0;
    Biquad hp;
    float amount = 0.0f;
};

//==============================================================================
// Пинг-понг дилей с фильтрами в петле обратной связи (тёмные, не мешающие повторы)
class PingPongDelay
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        lineL.prepare ((int) (sr * 2.5));
        lineR.prepare ((int) (sr * 2.5));
        for (auto* f : { &hpL, &hpR }) { f->setHighPass (sr, 350.0); f->reset(); }
        for (auto* f : { &lpL, &lpR }) { f->setLowPass (sr, 4500.0); f->reset(); }
        currentDelay = (float) (sr * 0.25);
    }

    void setParams (float delaySeconds, float feedback, float mix01) noexcept
    {
        targetDelay = (float) std::clamp ((double) delaySeconds * sr, 1.0, sr * 2.4);
        fb = std::clamp (feedback, 0.0f, 0.92f);
        mix = mix01;
    }

    inline void process (float in, float& l, float& r) noexcept
    {
        currentDelay += (targetDelay - currentDelay) * 0.0005f;   // плавная смена темпа

        const float dl = lineL.read (currentDelay);
        const float dr = lineR.read (currentDelay);

        // моно-вход идёт в левую линию, правая получает отражение левой
        lineL.push (lpL.process (hpL.process (in + dr * fb)));
        lineR.push (lpR.process (hpR.process (dl)));

        l += dl * mix;
        r += dr * mix;
    }

private:
    double sr = 44100.0;
    ModDelayLine lineL, lineR;
    Biquad hpL, hpR, lpL, lpR;
    float currentDelay = 0.0f, targetDelay = 0.0f, fb = 0.3f, mix = 0.0f;
};

//==============================================================================
// Freeverb (Jezar at Dreampoint, public domain) — компактная реализация
class Reverb
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const double k = sr / 44100.0;
        static const int combT[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int apT[4]   = { 556, 441, 341, 225 };
        for (int ch = 0; ch < 2; ++ch)
        {
            const int spread = ch == 0 ? 0 : 23;
            for (int i = 0; i < 8; ++i) comb[ch][i].init ((int) ((combT[i] + spread) * k));
            for (int i = 0; i < 4; ++i) ap[ch][i].init ((int) ((apT[i] + spread) * k));
        }
        preDelay.prepare ((int) (sr * 0.1));
        hp.setHighPass (sr, 280.0); hp.reset();
        lp.setLowPass (sr, 7500.0); lp.reset();
    }

    void setParams (float size01, float mix01) noexcept
    {
        const float fbk = 0.70f + 0.28f * std::clamp (size01, 0.0f, 1.0f);
        const float damp = 0.25f;
        for (auto& chan : comb)
            for (auto& c : chan) { c.feedback = fbk; c.damp = damp; }
        mix = mix01;
    }

    inline void process (float in, float& l, float& r) noexcept
    {
        if (mix <= 0.0f) return;
        preDelay.push (in);
        const float x = lp.process (hp.process (preDelay.read ((float) (sr * 0.025)))) * 0.015f;

        float outs[2] = { 0.0f, 0.0f };
        for (int ch = 0; ch < 2; ++ch)
        {
            float acc = 0.0f;
            for (auto& c : comb[ch]) acc += c.process (x);
            for (auto& a : ap[ch])   acc = a.process (acc);
            outs[ch] = acc;
        }
        l += outs[0] * mix * 3.0f;
        r += outs[1] * mix * 3.0f;
    }

private:
    struct Comb
    {
        std::vector<float> b; int i = 0; float store = 0.0f, feedback = 0.8f, damp = 0.25f;
        void init (int n) { b.assign ((size_t) std::max (1, n), 0.0f); i = 0; store = 0.0f; }
        inline float process (float x) noexcept
        {
            const float out = b[(size_t) i];
            store = out * (1.0f - damp) + store * damp;
            b[(size_t) i] = x + store * feedback;
            if (++i >= (int) b.size()) i = 0;
            return out;
        }
    };
    struct Allpass
    {
        std::vector<float> b; int i = 0;
        void init (int n) { b.assign ((size_t) std::max (1, n), 0.0f); i = 0; }
        inline float process (float x) noexcept
        {
            const float bo = b[(size_t) i];
            b[(size_t) i] = x + bo * 0.5f;
            if (++i >= (int) b.size()) i = 0;
            return bo - x;
        }
    };

    double sr = 44100.0;
    Comb comb[2][8];
    Allpass ap[2][4];
    ModDelayLine preDelay;
    Biquad hp, lp;
    float mix = 0.0f;
};
} // namespace mp
