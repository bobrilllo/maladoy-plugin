#pragma once
// Полная вокальная цепочка "Maladoy Prince":
//
//  вход -> Low Cut -> АВТОТЮН -> Де-эссер -> EQ (грязь/присутствие/воздух)
//       -> Компрессор -> Сатурация -> Дублер (стерео) -> + Дилей -> + Ревер -> выход
//
// Чистый C++: класс тестируется без JUCE (см. tests/offline_test.cpp).

#include "AutoTune.h"
#include "Effects.h"

namespace mp
{
struct ChainParams
{
    float inputDb      = 0.0f;
    // тюн
    float tuneAmount   = 1.0f;      // 0..1
    int   key          = 0;         // 0 = C, 1 = C#, ... 11 = B
    Scale scale        = Scale::Minor;
    float retuneMs     = 0.0f;      // 0 = жёстко
    float pitchSemis   = 0.0f;      // общий сдвиг высоты (-12..+12)
    // тон
    float lowCutHz     = 110.0f;
    float deEss        = 0.5f;      // 0..1
    float mudDb        = -3.0f;     // 350 Гц
    float presenceDb   = 3.0f;      // 3.5 кГц
    float airDb        = 5.0f;      // полка 10 кГц
    // динамика / окрас
    float comp         = 0.6f;      // 0..1
    float driveDb      = 6.0f;
    float satMix       = 0.35f;
    // пространство
    float doubler      = 0.35f;
    float delayMix     = 0.18f;
    float delaySeconds = 0.4615f;   // 1/4 при 130 BPM
    float delayFb      = 0.35f;
    float reverbMix    = 0.15f;
    float reverbSize   = 0.6f;
    float outputDb     = 0.0f;
};

class VocalChain
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        tune.prepare (sr);
        deEsser.prepare (sr);
        comp.prepare (sr);
        sat.prepare (sr);
        doubler.prepare (sr);
        delay.prepare (sr);
        reverb.prepare (sr);
        for (auto* f : { &lowCut1, &lowCut2, &mud, &presence, &air }) f->reset();
        filtersDirty = true;
        setParams (p);
    }

    int getLatency() const noexcept { return tune.getLatency(); }

    void setParams (const ChainParams& np) noexcept
    {
        auto changed = [] (float a, float b) { return std::abs (a - b) > 1.0e-6f; };
        if (filtersDirty || changed (np.lowCutHz, p.lowCutHz) || changed (np.mudDb, p.mudDb)
            || changed (np.presenceDb, p.presenceDb) || changed (np.airDb, p.airDb))
        {
            // 24 дБ/окт срез низа (две секции Баттерворта 4-го порядка)
            lowCut1.setHighPass (sr, np.lowCutHz, 0.5412);
            lowCut2.setHighPass (sr, np.lowCutHz, 1.3065);
            mud.setPeak (sr, 350.0, 1.0, np.mudDb);
            presence.setPeak (sr, 3500.0, 0.9, np.presenceDb);
            air.setHighShelf (sr, 10000.0, np.airDb, 0.8);
            filtersDirty = false;
        }

        p = np;
        inGain  = dbToGain (p.inputDb);
        outGain = dbToGain (p.outputDb);

        tune.setParams (p.key, p.scale, p.retuneMs, p.tuneAmount, p.pitchSemis);
        deEsser.setAmount (p.deEss);

        // одна ручка "COMP": порог ниже и ratio выше, плюс авто-мейкап
        const float thr   = -6.0f - 26.0f * p.comp;
        const float ratio = 1.5f + 4.5f * p.comp;
        const float makeup = (-thr) * (1.0f - 1.0f / ratio) * 0.45f;
        comp.setParams (thr, ratio, makeup);

        sat.setParams (p.driveDb, p.satMix);
        doubler.setAmount (p.doubler);
        delay.setParams (p.delaySeconds, p.delayFb, p.delayMix);
        reverb.setParams (p.reverbSize, p.reverbMix);
    }

    inline void process (float in, float& outL, float& outR) noexcept
    {
        float x = in * inGain;
        x = lowCut2.process (lowCut1.process (x));
        x = tune.process (x);
        x = deEsser.process (x);
        x = air.process (presence.process (mud.process (x)));
        x = comp.process (x);
        x = sat.process (x);

        float l, r;
        doubler.process (x, l, r);
        delay.process (x, l, r);
        reverb.process (x, l, r);

        outL = l * outGain;
        outR = r * outGain;
    }

    const AutoTune& getAutoTune() const noexcept { return tune; }
    float getGainReductionDb() const noexcept { return comp.getGainReductionDb(); }

private:
    double sr = 44100.0;
    ChainParams p;
    bool filtersDirty = true;
    float inGain = 1.0f, outGain = 1.0f;

    Biquad lowCut1, lowCut2, mud, presence, air;
    AutoTune tune;
    DeEsser deEsser;
    Compressor comp;
    Saturator sat;
    Doubler doubler;
    PingPongDelay delay;
    Reverb reverb;
};
} // namespace mp
