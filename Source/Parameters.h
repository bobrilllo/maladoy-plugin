#pragma once
// ID параметров и заводские пресеты.

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <utility>

namespace ParamID
{
    inline constexpr const char* input      = "input";
    inline constexpr const char* tuneAmount = "tuneAmount";
    inline constexpr const char* key        = "key";
    inline constexpr const char* scale      = "scale";
    inline constexpr const char* retune     = "retune";
    inline constexpr const char* pitch      = "pitch";
    inline constexpr const char* lowCut     = "lowCut";
    inline constexpr const char* deEss      = "deEss";
    inline constexpr const char* mud        = "mud";
    inline constexpr const char* presence   = "presence";
    inline constexpr const char* air        = "air";
    inline constexpr const char* comp       = "comp";
    inline constexpr const char* drive      = "drive";
    inline constexpr const char* satMix     = "satMix";
    inline constexpr const char* doubler    = "doubler";
    inline constexpr const char* delayDiv   = "delayDiv";
    inline constexpr const char* delayMix   = "delayMix";
    inline constexpr const char* delayFb    = "delayFb";
    inline constexpr const char* reverbMix  = "reverbMix";
    inline constexpr const char* reverbSize = "reverbSize";
    inline constexpr const char* output     = "output";
}

inline const juce::StringArray& keyNames()
{
    static const juce::StringArray names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names;
}

inline const juce::StringArray& scaleNames()
{
    static const juce::StringArray names { "Major", "Minor", "Harmonic Minor", "Minor Pentatonic", "Chromatic" };
    return names;
}

inline const juce::StringArray& delayDivNames()
{
    static const juce::StringArray names { "1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2" };
    return names;
}

inline float delayDivToBeats (int index)
{
    static const float beats[] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
    return beats[juce::jlimit (0, 5, index)];
}

//==============================================================================
struct Preset
{
    juce::String name;
    std::vector<std::pair<const char*, float>> values;   // для choice-параметров — индекс
};

// Заводские пресеты. Тональность (key/scale) пресеты НЕ меняют —
// её нужно выставить под свой бит.
inline const std::vector<Preset>& factoryPresets()
{
    using namespace ParamID;
    static const std::vector<Preset> presets
    {
        { "Maladoy Prince - Main",
          { { tuneAmount, 1.0f }, { retune, 0.0f }, { pitch, 0.0f },
            { lowCut, 110.0f }, { deEss, 0.5f }, { mud, -3.0f }, { presence, 3.0f }, { air, 5.0f },
            { comp, 0.6f }, { drive, 6.0f }, { satMix, 0.35f },
            { doubler, 0.35f }, { delayDiv, 3.0f }, { delayMix, 0.18f }, { delayFb, 0.35f },
            { reverbMix, 0.15f }, { reverbSize, 0.6f }, { input, 0.0f }, { output, 0.0f } } },

        { "Maladoy Prince - Hook",
          { { tuneAmount, 1.0f }, { retune, 0.0f }, { pitch, 0.0f },
            { lowCut, 120.0f }, { deEss, 0.55f }, { mud, -4.0f }, { presence, 3.5f }, { air, 6.5f },
            { comp, 0.7f }, { drive, 8.0f }, { satMix, 0.4f },
            { doubler, 0.65f }, { delayDiv, 3.0f }, { delayMix, 0.22f }, { delayFb, 0.4f },
            { reverbMix, 0.22f }, { reverbSize, 0.72f }, { input, 0.0f }, { output, -1.0f } } },

        { "Maladoy Prince - Adlibs",
          { { tuneAmount, 1.0f }, { retune, 0.0f }, { pitch, 0.0f },
            { lowCut, 320.0f }, { deEss, 0.4f }, { mud, -6.0f }, { presence, 6.0f }, { air, 2.0f },
            { comp, 0.8f }, { drive, 14.0f }, { satMix, 0.6f },
            { doubler, 0.2f }, { delayDiv, 2.0f }, { delayMix, 0.32f }, { delayFb, 0.45f },
            { reverbMix, 0.3f }, { reverbSize, 0.75f }, { input, 0.0f }, { output, -3.0f } } },

        { "Maladoy Prince - Hyper (+3 st)",
          { { tuneAmount, 1.0f }, { retune, 0.0f }, { pitch, 3.0f },
            { lowCut, 150.0f }, { deEss, 0.6f }, { mud, -3.0f }, { presence, 4.0f }, { air, 6.0f },
            { comp, 0.7f }, { drive, 10.0f }, { satMix, 0.45f },
            { doubler, 0.45f }, { delayDiv, 1.0f }, { delayMix, 0.2f }, { delayFb, 0.35f },
            { reverbMix, 0.2f }, { reverbSize, 0.65f }, { input, 0.0f }, { output, -1.0f } } },

        { "Natural (soft tune)",
          { { tuneAmount, 0.8f }, { retune, 45.0f }, { pitch, 0.0f },
            { lowCut, 90.0f }, { deEss, 0.4f }, { mud, -2.0f }, { presence, 2.0f }, { air, 3.0f },
            { comp, 0.45f }, { drive, 3.0f }, { satMix, 0.2f },
            { doubler, 0.15f }, { delayDiv, 3.0f }, { delayMix, 0.1f }, { delayFb, 0.25f },
            { reverbMix, 0.12f }, { reverbSize, 0.5f }, { input, 0.0f }, { output, 0.0f } } },
    };
    return presets;
}
