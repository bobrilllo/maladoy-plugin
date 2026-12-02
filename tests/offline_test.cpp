// Оффлайн-тест DSP без JUCE:
//   g++ -O2 -std=c++17 -ISource tests/offline_test.cpp -o offline_test && ./offline_test [sampleRate]
// 1) Проверяет, что автотюн притягивает фальшивые ноты к нотам гаммы.
// 2) Прогоняет полную цепочку: нет NaN/Inf, уровень адекватный.
// 3) Меряет нагрузку на CPU.
// Пишет out_dry.wav / out_tuned.wav / out_full.wav для прослушивания.

#include "dsp/VocalChain.h"
#include <cstdio>
#include <cstdint>
#include <vector>
#include <chrono>
#include <random>
#include <cstdlib>

using namespace mp;

static void writeWav (const char* path, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    FILE* f = std::fopen (path, "wb");
    if (! f) return;
    const uint32_t n = (uint32_t) L.size(), dataBytes = n * 4;
    auto u32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + dataBytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (1); u16 (2); u32 ((uint32_t) sr); u32 ((uint32_t) sr * 4); u16 (4); u16 (16);
    std::fwrite ("data", 1, 4, f); u32 (dataBytes);
    for (uint32_t i = 0; i < n; ++i)
        for (float v : { L[i], R[i] })
        {
            const int16_t s = (int16_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 32767.0f);
            std::fwrite (&s, 2, 1, f);
        }
    std::fclose (f);
}

// "Голос": сумма гармоник с формантной огибающей + вибрато
struct SynthVoice
{
    double phase = 0.0;
    float next (double freq, double sr)
    {
        phase += freq / sr;
        if (phase > 1.0) phase -= 1.0;
        float s = 0.0f;
        for (int h = 1; h * freq < 5000.0; ++h)
        {
            const double hf = h * freq;
            // грубые форманты ~ 700 Гц и 1200 Гц (гласная "а")
            const double fm = 1.0 / (1.0 + std::pow ((hf - 700.0) / 300.0, 2))
                            + 0.6 / (1.0 + std::pow ((hf - 1200.0) / 350.0, 2)) + 0.05;
            s += (float) (fm * std::sin (2.0 * kPi * h * phase) / h);
        }
        return s * 0.25f;
    }
};

static double midiToHz (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

int main (int argc, char** argv)
{
    const int sr = argc > 1 ? std::atoi (argv[1]) : 48000;
    std::printf ("Sample rate: %d\n", sr);
    int failures = 0;

    // ---------------- 1. точность тюна ----------------
    struct Seg { double midi; double seconds; };
    // A минор (A B C D E F G). Все ноты специально мимо.
    const std::vector<Seg> segs = {
        { 57.40, 0.8 },   // A3 + 40 центов  -> A3 (57)
        { 59.70, 0.8 },   // B3 + 70 центов -> C4 (60), т.к. ближе к C
        { 60.35, 0.8 },   // C4 + 35 центов  -> C4 (60)
        { 63.70, 0.8 },   // E4 - 30 центов  -> E4 (64)
        { 66.40, 0.8 },   // F#4+40 (F# нет в A миноре) -> G4 (67)? ближайшая разрешённая: 67 (0.6) / 65 (1.4) -> 67
    };
    const int expected[] = { 57, 60, 60, 64, 67 };

    ChainParams tp;
    tp.key = 9; tp.scale = Scale::Minor; tp.retuneMs = 0.0f; tp.tuneAmount = 1.0f;
    tp.lowCutHz = 40.0f; tp.deEss = 0.0f; tp.mudDb = 0; tp.presenceDb = 0; tp.airDb = 0;
    tp.comp = 0.0f; tp.satMix = 0.0f; tp.doubler = 0.0f; tp.delayMix = 0.0f; tp.reverbMix = 0.0f;

    VocalChain chain;
    chain.prepare (sr);
    chain.setParams (tp);
    // у компрессора с comp=0 всё равно мягкий порог -6 дБ — сигнал тихий, не влияет
    const int latency = chain.getLatency();
    std::printf ("Latency: %d samples (%.1f ms)\n", latency, 1000.0 * latency / sr);

    std::vector<float> dry, outL, outR;
    SynthVoice voice;
    std::mt19937 rng (1);
    std::normal_distribution<double> jitter (0.0, 0.03);
    double vibPhase = 0.0;
    for (auto& s : segs)
    {
        const int n = (int) (s.seconds * sr);
        for (int i = 0; i < n; ++i)
        {
            vibPhase += 5.5 / sr;
            const double m = s.midi + 0.08 * std::sin (2.0 * kPi * vibPhase);  // лёгкое вибрато ±8 центов
            const float x = voice.next (midiToHz (m), sr);
            float l, r;
            chain.process (x, l, r);
            dry.push_back (x); outL.push_back (l); outR.push_back (r);
        }
    }
    writeWav ("out_dry.wav", dry, dry, sr);
    writeWav ("out_tuned.wav", outL, outR, sr);

    // меряем высоту выхода отдельным детектором в середине каждого сегмента
    {
        size_t pos = 0;
        for (size_t si = 0; si < segs.size(); ++si)
        {
            const int n = (int) (segs[si].seconds * sr);
            PitchDetector pd; pd.prepare (sr);
            double sum = 0; int cnt = 0;
            const size_t a = pos + (size_t) latency + (size_t) (0.25 * sr);
            const size_t b = pos + (size_t) latency + (size_t) (n - 0.05 * sr);
            for (size_t i = a - (size_t) (0.05 * sr); i < b && i < outL.size(); ++i)
                if (pd.push (outL[i]) && i > a && pd.isVoiced())
                {
                    sum += 69.0 + 12.0 * std::log2 (pd.getFrequency() / 440.0);
                    ++cnt;
                }
            const double meas = cnt ? sum / cnt : -1;
            const double cents = (meas - expected[si]) * 100.0;
            const bool ok = cnt > 0 && std::abs (cents) < 12.0;
            std::printf ("seg %zu: in %.2f -> out %.3f (target %d, err %+.1f cents) %s\n",
                         si, segs[si].midi, meas, expected[si], cents, ok ? "OK" : "FAIL");
            if (! ok) ++failures;
            pos += (size_t) n;
        }
    }

    // ---------------- 2. полная цепочка ----------------
    {
        ChainParams fp; // значения по умолчанию = пресет "Main"
        VocalChain full;
        full.prepare (sr);
        full.setParams (fp);
        std::vector<float> L, R;
        SynthVoice v2;
        double peak = 0, sumSq = 0;
        bool bad = false;
        const int n = sr * 4;
        auto t0 = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < n; ++i)
        {
            const double t = (double) i / sr;
            // фраза: нота каждые 0.5с + паузы-"согласные" (шум)
            const int step = (int) (t * 2.0);
            const double notes[] = { 57.3, 60.4, 64.2, 62.6, 59.8, 57.1, 55.3, 57.0 };
            const double ph = t * 2.0 - step;
            float x = ph < 0.85 ? v2.next (midiToHz (notes[step % 8]), sr) * 0.5f
                                : (float) jitter (rng) * 0.5f;
            float l, r;
            full.process (x, l, r);
            if (! std::isfinite (l) || ! std::isfinite (r)) bad = true;
            peak = std::max (peak, (double) std::max (std::abs (l), std::abs (r)));
            sumSq += l * l;
            L.push_back (l); R.push_back (r);
        }
        auto t1 = std::chrono::high_resolution_clock::now();
        const double secs = std::chrono::duration<double> (t1 - t0).count();
        writeWav ("out_full.wav", L, R, sr);
        std::printf ("Full chain: peak %.3f, rms %.3f dBFS, finite=%s\n",
                     peak, 10.0 * std::log10 (sumSq / n + 1e-12), bad ? "NO" : "yes");
        std::printf ("CPU: %.2f%% of one core (4 s audio in %.3f s)\n", 100.0 * secs / 4.0, secs);
        if (bad || peak > 4.0 || peak < 0.01) ++failures;
    }

    std::printf (failures == 0 ? "ALL TESTS PASSED\n" : "%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
