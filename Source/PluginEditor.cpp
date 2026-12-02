#include "PluginEditor.h"

using namespace juce;

namespace
{
const Colour bgTop    (0xff15101f);
const Colour bgBottom (0xff0b0910);
const Colour panel    (0xff1e1729);
const Colour accent   (0xffd94cff);   // неоново-розовый/фиолетовый
const Colour accent2  (0xff6f8cff);
const Colour textCol  (0xffeae4f5);
const Colour dimText  (0xff9a90ad);

String ru (const char* utf8) { return String::fromUTF8 (utf8); }

String midiName (int m)
{
    if (m < 0) return "-";
    return keyNames()[m % 12] + String (m / 12 - 1);
}
} // namespace

//==============================================================================
PrinceLookAndFeel::PrinceLookAndFeel()
{
    setColour (Slider::textBoxTextColourId, textCol);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Label::textColourId, dimText);
    setColour (ComboBox::backgroundColourId, panel.brighter (0.15f));
    setColour (ComboBox::outlineColourId, accent.withAlpha (0.5f));
    setColour (ComboBox::textColourId, textCol);
    setColour (ComboBox::arrowColourId, accent);
    setColour (PopupMenu::backgroundColourId, panel);
    setColour (PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.4f));
    setColour (PopupMenu::textColourId, textCol);
}

void PrinceLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                          float startAngle, float endAngle, Slider&)
{
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float lineW = 4.0f;
    const float arcR = radius - lineW;
    const float angle = startAngle + pos * (endAngle - startAngle);

    // фоновая дуга
    Path bgArc;
    bgArc.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (Colours::white.withAlpha (0.08f));
    g.strokePath (bgArc, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));

    // значение
    Path valArc;
    valArc.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
    g.setGradientFill (ColourGradient (accent2, c.x - radius, c.y, accent, c.x + radius, c.y, false));
    g.strokePath (valArc, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));

    // ручка
    const float knobR = arcR - 7.0f;
    g.setColour (panel.brighter (0.25f));
    g.fillEllipse (c.x - knobR, c.y - knobR, knobR * 2, knobR * 2);
    g.setColour (Colours::black.withAlpha (0.4f));
    g.drawEllipse (c.x - knobR, c.y - knobR, knobR * 2, knobR * 2, 1.0f);

    Path pointer;
    pointer.addRoundedRectangle (-1.5f, -knobR + 4.0f, 3.0f, knobR * 0.45f, 1.5f);
    g.setColour (textCol);
    g.fillPath (pointer, AffineTransform::rotation (angle).translated (c.x, c.y));
}

//==============================================================================
MaladoyPrinceEditor::MaladoyPrinceEditor (MaladoyPrinceProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    using namespace ParamID;
    tuneSec  = { ru ("АВТОТЮН"), {} };
    toneSec  = { ru ("ТОН"), {} };
    colorSec = { ru ("ДИНАМИКА И ОКРАС"), {} };
    spaceSec = { ru ("ПРОСТРАНСТВО"), {} };

    addCombo (key,   "Тональность", keyNames());
    addCombo (scale, "Лад", scaleNames());
    addKnob (tuneAmount, "Сила");
    addKnob (retune,     "Скорость");
    addKnob (pitch,      "Питч");

    addKnob (lowCut,   "Срез низа");
    addKnob (deEss,    "Де-эссер");
    addKnob (mud,      "Грязь 350");
    addKnob (presence, "Присутствие");
    addKnob (air,      "Воздух");

    addKnob (input,  "Вход");
    addKnob (comp,   "Компрессор");
    addKnob (drive,  "Драйв");
    addKnob (satMix, "Сатурация");
    addKnob (output, "Выход");

    addKnob (doubler,    "Дублер");
    addCombo (delayDiv,  "Дилей", delayDivNames());
    addKnob (delayMix,   "Дилей микс");
    addKnob (delayFb,    "Повторы");
    addKnob (reverbMix,  "Ревер");
    addKnob (reverbSize, "Размер");

    // пресеты
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0)
        {
            proc.setCurrentProgram (idx);
            proc.updateHostDisplay (AudioProcessorListener::ChangeDetails().withProgramChanged (true));
        }
    };
    addAndMakeVisible (presetBox);

    setSize (980, 610);
    startTimerHz (30);
}

MaladoyPrinceEditor::~MaladoyPrinceEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

MaladoyPrinceEditor::Knob& MaladoyPrinceEditor::addKnob (const char* paramId, const char* labelUtf8)
{
    auto k = std::make_unique<Knob>();
    k->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
    k->slider.setPopupDisplayEnabled (false, false, this);
    k->slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    k->label.setText (ru (labelUtf8), dontSendNotification);
    k->label.setJustificationType (Justification::centred);
    k->label.setFont (Font (FontOptions (13.0f, Font::bold)));
    k->attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k->slider);
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
    knobById[paramId] = k.get();
    knobs.push_back (std::move (k));
    return *knobs.back();
}

MaladoyPrinceEditor::Combo& MaladoyPrinceEditor::addCombo (const char* paramId, const char* labelUtf8,
                                                           const StringArray& items)
{
    auto c = std::make_unique<Combo>();
    c->box.addItemList (items, 1);
    c->label.setText (ru (labelUtf8), dontSendNotification);
    c->label.setJustificationType (Justification::centred);
    c->label.setFont (Font (FontOptions (13.0f, Font::bold)));
    c->attachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, paramId, c->box);
    addAndMakeVisible (c->box);
    addAndMakeVisible (c->label);
    comboById[paramId] = c.get();
    combos.push_back (std::move (c));
    return *combos.back();
}

//==============================================================================
void MaladoyPrinceEditor::timerCallback()
{
    const float det = proc.getDetectedMidi();
    const int tgt = proc.getTargetMidi();
    String t;
    if (det < 0.0f || tgt < 0)
        t = "-";
    else
    {
        const int cents = roundToInt ((det - (float) tgt) * 100.0f);
        t = midiName (roundToInt (det)) + "  ->  " + midiName (tgt)
            + "   (" + (cents > 0 ? "+" : "") + String (cents) + " ct)";
    }
    const float gr = proc.getGainReductionDb();
    if (t != noteText || std::abs (gr - grDisplay) > 0.2f)
    {
        noteText = t;
        grDisplay = gr;
        repaint (0, 0, getWidth(), 78);
    }
}

void MaladoyPrinceEditor::paint (Graphics& g)
{
    g.setGradientFill (ColourGradient (bgTop, 0, 0, bgBottom, 0, (float) getHeight(), false));
    g.fillAll();

    // заголовок
    g.setColour (accent);
    g.setFont (Font (FontOptions (30.0f, Font::bold)));
    g.drawText ("MALADOY PRINCE", 24, 14, 360, 34, Justification::centredLeft);
    g.setColour (dimText);
    g.setFont (Font (FontOptions (13.0f)));
    g.drawText (ru ("вокальная цепочка: автотюн / EQ / компрессор / дабл / дилей / ревер"),
                24, 48, 460, 18, Justification::centredLeft);

    // индикатор нот
    auto noteArea = Rectangle<int> (470, 16, 230, 48);
    g.setColour (panel);
    g.fillRoundedRectangle (noteArea.toFloat(), 8.0f);
    g.setColour (dimText);
    g.setFont (Font (FontOptions (11.0f)));
    g.drawText (ru ("НОТА  (вход -> цель)"), noteArea.withHeight (18).translated (0, 3), Justification::centred);
    g.setColour (textCol);
    g.setFont (Font (FontOptions (17.0f, Font::bold)));
    g.drawText (noteText, noteArea.withTrimmedTop (18), Justification::centred);

    // индикатор компрессии
    g.setColour (dimText);
    g.setFont (Font (FontOptions (11.0f)));
    g.drawText (ru ("Компрессия: ") + String (-grDisplay, 1) + " dB",
                getWidth() - 220, 56, 196, 18, Justification::centred);

    for (auto* s : { &tuneSec, &toneSec, &colorSec, &spaceSec })
    {
        g.setColour (panel);
        g.fillRoundedRectangle (s->bounds.toFloat(), 10.0f);
        g.setColour (accent.withAlpha (0.25f));
        g.drawRoundedRectangle (s->bounds.toFloat().reduced (0.5f), 10.0f, 1.0f);
        g.setColour (accent);
        g.setFont (Font (FontOptions (14.0f, Font::bold)));
        g.drawText (s->title, s->bounds.getX() + 14, s->bounds.getY() + 8, 300, 18, Justification::centredLeft);
    }
}

void MaladoyPrinceEditor::resized()
{
    presetBox.setBounds (getWidth() - 220, 26, 196, 28);

    const int pad = 14, top1 = 82, rowH = 252;
    tuneSec.bounds  = { pad, top1, 380, rowH };
    toneSec.bounds  = { pad * 2 + 380, top1, getWidth() - pad * 3 - 380, rowH };
    colorSec.bounds = { pad, top1 + rowH + pad, 460, rowH };
    spaceSec.bounds = { pad * 2 + 460, top1 + rowH + pad, getWidth() - pad * 3 - 460, rowH };

    auto placeKnob = [this] (const char* id, Rectangle<int> r)
    {
        auto* k = knobById[id];
        k->label.setBounds (r.removeFromTop (20));
        k->slider.setBounds (r);
    };
    auto placeCombo = [this] (const char* id, Rectangle<int> r)
    {
        auto* c = comboById[id];
        c->label.setBounds (r.removeFromTop (20));
        c->box.setBounds (r.withSizeKeepingCentre (r.getWidth() - 8, 26));
    };

    // ряд ручек в секции
    auto row = [&] (const Section& s, std::initializer_list<const char*> ids, int yOffset, int height)
    {
        auto area = s.bounds.reduced (10, 0).withTrimmedTop (yOffset).withHeight (height);
        const int w = area.getWidth() / (int) ids.size();
        for (auto* id : ids)
        {
            auto cell = area.removeFromLeft (w);
            if (knobById.count (id)) placeKnob (id, cell);
            else                     placeCombo (id, cell.withHeight (60).withY (cell.getCentreY() - 30));
        }
    };

    using namespace ParamID;
    // АВТОТЮН: сверху тональность/лад, ниже ручки
    {
        auto area = tuneSec.bounds.reduced (14, 0).withTrimmedTop (32).withHeight (52);
        placeCombo (key,   area.removeFromLeft (area.getWidth() / 2).reduced (4, 0));
        placeCombo (scale, area.reduced (4, 0));
    }
    row (tuneSec,  { tuneAmount, retune, pitch }, 98, 140);
    row (toneSec,  { lowCut, deEss, mud, presence, air }, 50, 160);
    row (colorSec, { input, comp, drive, satMix, output }, 50, 160);
    row (spaceSec, { doubler, delayDiv, delayMix, delayFb, reverbMix, reverbSize }, 50, 160);
}
