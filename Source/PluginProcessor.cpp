#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout MaladoyPrinceProcessor::createLayout()
{
    using P = AudioParameterFloat;
    using namespace ParamID;
    std::vector<std::unique_ptr<RangedAudioParameter>> ps;

    auto db = [] (float v, int) { return String (v, 1) + " dB"; };
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto hz = [] (float v, int) { return String (roundToInt (v)) + " Hz"; };
    auto ms = [] (float v, int) { return String (roundToInt (v)) + " ms"; };
    auto st = [] (float v, int) { return (v > 0 ? "+" : "") + String (v, 1) + " st"; };

    auto fl = [&] (const char* id, const char* name, NormalisableRange<float> r, float def,
                   std::function<String (float, int)> fmt)
    {
        ps.push_back (std::make_unique<P> (ParameterID { id, 1 }, name, r, def,
                                           AudioParameterFloatAttributes().withStringFromValueFunction (fmt)));
    };

    NormalisableRange<float> retuneRange (0.0f, 200.0f, 1.0f);   retuneRange.setSkewForCentre (30.0f);
    NormalisableRange<float> lowCutRange (20.0f, 500.0f, 1.0f);  lowCutRange.setSkewForCentre (120.0f);

    fl (input,      "Input",       { -24.0f, 24.0f, 0.1f }, 0.0f, db);
    fl (tuneAmount, "Tune Amount", { 0.0f, 1.0f, 0.01f },   1.0f, pct);
    ps.push_back (std::make_unique<AudioParameterChoice> (ParameterID { key, 1 },   "Key",   keyNames(),   9));   // A
    ps.push_back (std::make_unique<AudioParameterChoice> (ParameterID { scale, 1 }, "Scale", scaleNames(), 1));   // Minor
    fl (retune,     "Retune Speed", retuneRange,            0.0f, ms);
    fl (pitch,      "Pitch",       { -12.0f, 12.0f, 0.1f }, 0.0f, st);
    fl (lowCut,     "Low Cut",     lowCutRange,             110.0f, hz);
    fl (deEss,      "De-Esser",    { 0.0f, 1.0f, 0.01f },   0.5f, pct);
    fl (mud,        "Mud 350Hz",   { -12.0f, 6.0f, 0.1f },  -3.0f, db);
    fl (presence,   "Presence 3.5k", { -6.0f, 12.0f, 0.1f }, 3.0f, db);
    fl (air,        "Air 10k",     { -6.0f, 12.0f, 0.1f },  5.0f, db);
    fl (comp,       "Compressor",  { 0.0f, 1.0f, 0.01f },   0.6f, pct);
    fl (drive,      "Drive",       { 0.0f, 24.0f, 0.1f },   6.0f, db);
    fl (satMix,     "Saturation Mix", { 0.0f, 1.0f, 0.01f }, 0.35f, pct);
    fl (doubler,    "Doubler",     { 0.0f, 1.0f, 0.01f },   0.35f, pct);
    ps.push_back (std::make_unique<AudioParameterChoice> (ParameterID { delayDiv, 1 }, "Delay Time", delayDivNames(), 3));
    fl (delayMix,   "Delay Mix",   { 0.0f, 1.0f, 0.01f },   0.18f, pct);
    fl (delayFb,    "Delay Feedback", { 0.0f, 0.9f, 0.01f }, 0.35f, pct);
    fl (reverbMix,  "Reverb Mix",  { 0.0f, 1.0f, 0.01f },   0.15f, pct);
    fl (reverbSize, "Reverb Size", { 0.0f, 1.0f, 0.01f },   0.6f, pct);
    fl (output,     "Output",      { -24.0f, 24.0f, 0.1f }, 0.0f, db);

    return { ps.begin(), ps.end() };
}

//==============================================================================
MaladoyPrinceProcessor::MaladoyPrinceProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    using namespace ParamID;
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    raw = { get (input), get (tuneAmount), get (key), get (scale), get (retune), get (pitch),
            get (lowCut), get (deEss), get (mud), get (presence), get (air), get (comp),
            get (drive), get (satMix), get (doubler), get (delayDiv), get (delayMix), get (delayFb),
            get (reverbMix), get (reverbSize), get (output) };
}

bool MaladoyPrinceProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != AudioChannelSet::stereo())
        return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

void MaladoyPrinceProcessor::prepareToPlay (double sampleRate, int)
{
    chain.prepare (sampleRate);
    setLatencySamples (chain.getLatency());   // FL Studio компенсирует задержку автотюна
}

void MaladoyPrinceProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();

    // темп проекта для дилея
    double bpm = 130.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                if (*b > 20.0 && *b < 400.0)
                    bpm = *b;

    mp::ChainParams p;
    p.inputDb      = raw.input->load();
    p.tuneAmount   = raw.tuneAmount->load();
    p.key          = (int) raw.key->load();
    p.scale        = (mp::Scale) (int) raw.scale->load();
    p.retuneMs     = raw.retune->load();
    p.pitchSemis   = raw.pitch->load();
    p.lowCutHz     = raw.lowCut->load();
    p.deEss        = raw.deEss->load();
    p.mudDb        = raw.mud->load();
    p.presenceDb   = raw.presence->load();
    p.airDb        = raw.air->load();
    p.comp         = raw.comp->load();
    p.driveDb      = raw.drive->load();
    p.satMix       = raw.satMix->load();
    p.doubler      = raw.doubler->load();
    p.delaySeconds = (float) (60.0 / bpm * delayDivToBeats ((int) raw.delayDiv->load()));
    p.delayMix     = raw.delayMix->load();
    p.delayFb      = raw.delayFb->load();
    p.reverbMix    = raw.reverbMix->load();
    p.reverbSize   = raw.reverbSize->load();
    p.outputDb     = raw.output->load();
    chain.setParams (p);

    const float* inL = numIn > 0 ? buffer.getReadPointer (0) : nullptr;
    const float* inR = numIn > 1 ? buffer.getReadPointer (1) : inL;
    float* outL = buffer.getWritePointer (0);
    float* outR = numOut > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int i = 0; i < n; ++i)
    {
        // вокал обрабатывается в моно, на выходе — стерео (дублер, дилей, ревер)
        const float mono = inL != nullptr ? 0.5f * (inL[i] + inR[i]) : 0.0f;
        float l, r;
        chain.process (mono, l, r);
        outL[i] = l;
        if (outR != nullptr) outR[i] = r;
    }

    for (int ch = 2; ch < numOut; ++ch)
        buffer.clear (ch, 0, n);

    grDb.store (chain.getGainReductionDb());
}

//==============================================================================
void MaladoyPrinceProcessor::setCurrentProgram (int index)
{
    const auto& presets = factoryPresets();
    if (! isPositiveAndBelow (index, (int) presets.size()))
        return;

    currentProgram = index;
    for (const auto& [id, value] : presets[(size_t) index].values)
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
}

const String MaladoyPrinceProcessor::getProgramName (int index)
{
    const auto& presets = factoryPresets();
    return isPositiveAndBelow (index, (int) presets.size()) ? presets[(size_t) index].name : String();
}

void MaladoyPrinceProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void MaladoyPrinceProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = ValueTree::fromXml (*xml);
            currentProgram = state.getProperty ("program", 0);
            apvts.replaceState (state);
        }
}

AudioProcessorEditor* MaladoyPrinceProcessor::createEditor()
{
    return new MaladoyPrinceEditor (*this);
}

// точка входа плагина
AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MaladoyPrinceProcessor();
}
