#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/VocalChain.h"
#include "Parameters.h"

class MaladoyPrinceProcessor : public juce::AudioProcessor
{
public:
    MaladoyPrinceProcessor();
    ~MaladoyPrinceProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    // Заводские пресеты видны в меню пресетов FL Studio
    int getNumPrograms() override { return (int) factoryPresets().size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // для индикатора нот в интерфейсе
    float getDetectedMidi() const noexcept { return chain.getAutoTune().getDetectedMidi(); }
    int   getTargetMidi() const noexcept   { return chain.getAutoTune().getTargetMidi(); }
    float getGainReductionDb() const noexcept { return grDb.load(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    mp::VocalChain chain;
    int currentProgram = 0;
    std::atomic<float> grDb { 0.0f };

    struct Raw
    {
        std::atomic<float>* input; std::atomic<float>* tuneAmount; std::atomic<float>* key;
        std::atomic<float>* scale; std::atomic<float>* retune; std::atomic<float>* pitch;
        std::atomic<float>* lowCut; std::atomic<float>* deEss; std::atomic<float>* mud;
        std::atomic<float>* presence; std::atomic<float>* air; std::atomic<float>* comp;
        std::atomic<float>* drive; std::atomic<float>* satMix; std::atomic<float>* doubler;
        std::atomic<float>* delayDiv; std::atomic<float>* delayMix; std::atomic<float>* delayFb;
        std::atomic<float>* reverbMix; std::atomic<float>* reverbSize; std::atomic<float>* output;
    } raw {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MaladoyPrinceProcessor)
};
