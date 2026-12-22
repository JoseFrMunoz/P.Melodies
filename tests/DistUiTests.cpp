// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 4 interface tests: the distortion page (layout of design 04, controls bound to the
// parameters, Bits and Frecuencia dimmed outside their modes), the transfer curve, the waveform
// display fed by the audio (trigger, shared scale, frozen on silence), the header and the chain row.

#include "TestHelpers.h"

#include "PluginEditor.h"
#include "ui/dist/DistPanel.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <set>

using namespace pm;
using namespace pmtest;
using Mode = dsp::dist::Mode;

namespace
{
/** An editor at its real size, with the distortion page shown. */
struct DistUi
{
    DistUi()
    {
        prepareProcessor (processor, 48000.0, 512, 2);
        editor.reset (processor.createEditorAndMakeActive());
        pmEditor().selectModule (ModuleId::distortion);
        page = &pmEditor().getModulePanel().getDistPanel();
    }
    ~DistUi() { processor.editorBeingDeleted (editor.get()); }

    PMelodiesEditor& pmEditor() { return dynamic_cast<PMelodiesEditor&> (*editor); }
    float value (const char* id)
    {
        auto* p = processor.getState().getParameter (id);
        return p->convertFrom0to1 (p->getValue());
    }

    /** Some audio through the plugin, then a refresh of the window. */
    void play (const juce::AudioBuffer<float>& input)
    {
        runProcessor (processor, input, blockSizes (input.getNumSamples(), 512, 512));
        pmEditor().refresh();
    }

    PMelodiesProcessor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    ui::DistPanel* page = nullptr;
};

juce::MouseEvent mouseEvent (juce::Component& c, juce::Point<float> position)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), position, {}, juce::MouseInputSource::defaultPressure,
             0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, position, now, 1, false };
}

/** Frames of a sine (input) and its hard clip at ±limit (output). */
std::vector<dsp::dist::ScopeFrame> sineFrames (int n, double frequency, double rate, float amplitude, double phase, float limit)
{
    std::vector<dsp::dist::ScopeFrame> frames ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const auto x = amplitude * (float) std::sin (twoPi * frequency * i / rate + phase);
        frames[(size_t) i] = { x, juce::jlimit (-limit, limit, x) };
    }
    return frames;
}
} // namespace

TEST_CASE ("Distortion page: laid out as design 04, inside the panel and without overlaps", "[ui][dist][phase4]")
{
    DistUi ui;
    auto& page = *ui.page;
    REQUIRE (page.isVisible());
    CHECK_FALSE (ui.pmEditor().getModulePanel().getSatPanel().isVisible());

    const auto inside = page.getLocalBounds();
    std::vector<juce::Component*> parts { &page.getOversamplingSelector(), &page.getModeCards(), &page.getCurveView(),
                                          &page.getWaveView() };
    for (int i = 0; i < ui::DistPanel::numKnobs; ++i)
        parts.push_back (&page.getKnob (i));

    for (size_t i = 0; i < parts.size(); ++i)
    {
        INFO (parts[i]->getTitle() << " " << parts[i]->getBounds().toString());
        CHECK (inside.contains (parts[i]->getBounds()));
        CHECK_FALSE (parts[i]->getBounds().isEmpty());
        for (size_t j = i + 1; j < parts.size(); ++j)
            CHECK_FALSE (parts[i]->getBounds().intersects (parts[j]->getBounds()));
    }

    CHECK (page.getModeCards().getNumCards() == 6);
    CHECK (page.getModeCards().getHeight() == ui::DistPanel::cardsHeight);
    CHECK (page.getCurveView().getWidth() == ui::DistPanel::curveWidth);
    CHECK (page.getCurveView().getHeight() == ui::DistPanel::displayHeight);
    CHECK (page.getWaveView().getHeight() == ui::DistPanel::displayHeight);
    CHECK (page.getWaveView().getX() > page.getCurveView().getRight());
    CHECK (page.getOversamplingSelector().getRight() <= inside.getRight() - 16);

    // The six cards side by side, each with its own icon.
    for (int i = 0; i < 6; ++i)
    {
        const auto card = page.getModeCards().getCardBounds (i);
        CHECK (card.getWidth() > 80.0f);
        CHECK_FALSE (ui::DistModeCards::iconOf (i).isEmpty());
        CHECK (juce::Rectangle<float> (0.0f, 0.0f, 40.0f, 30.0f).contains (ui::DistModeCards::iconOf (i).getBounds()));
        if (i > 0)
            CHECK (card.getX() > page.getModeCards().getCardBounds (i - 1).getRight());
    }

    // Knobs in the order of the design, Bits and Frecuencia last, to the right of the divider.
    const juce::StringArray order { param::id::distPreHp, param::id::distPreLp, param::id::distDrive, param::id::distTone,
                                    param::id::distMix,   param::id::distOutput, param::id::distBits, param::id::distRate };
    for (int i = 0; i < ui::DistPanel::numKnobs; ++i)
    {
        INFO (order[i]);
        CHECK (page.getKnob (i).getParameter().getParameterID() == order[i]);
        if (i > 0)
            CHECK (page.getKnob (i).getX() > page.getKnob (i - 1).getRight());
        CHECK (page.getKnob (i).getY() > page.getWaveView().getBottom());
    }
}

TEST_CASE ("Distortion page: controls follow the parameters both ways, with the values of design 04", "[ui][dist][phase4]")
{
    DistUi ui;
    auto& page = *ui.page;

    // Defaults (answer 10).
    CHECK (page.getModeCards().getSelectedIndex() == 0);
    CHECK (page.getOversamplingSelector().getSelectedIndex() == 0);
    CHECK (page.findKnob (param::id::distPreHp)->getValueText() == "20,0 Hz");
    CHECK (page.findKnob (param::id::distPreLp)->getValueText() == "20,0 kHz");
    CHECK (page.findKnob (param::id::distDrive)->getValueText() == "0 dB");
    CHECK (page.findKnob (param::id::distTone)->getValueText() == "0");
    CHECK (page.findKnob (param::id::distMix)->getValueText() == "100 %");
    CHECK (page.findKnob (param::id::distOutput)->getValueText() == "0 dB");
    CHECK (page.findKnob (param::id::distBits)->getValueText() == "8");
    CHECK (page.findKnob (param::id::distRate)->getValueText() == "11,0 kHz");

    // A click on a card selects the mode; the host changing it moves the card.
    auto& cards = page.getModeCards();
    cards.mouseDown (mouseEvent (cards, cards.getCardBounds (3).getCentre()));
    CHECK (ui.value (param::id::distType) == 3.0f);
    setParameter (ui.processor, param::id::distType, 4.0f);
    CHECK (cards.getSelectedIndex() == 4);

    page.getOversamplingSelector().setSelectedIndex (2);
    CHECK (ui.value (param::id::distOversampling) == 2.0f);

    // The values of the design.
    setParameter (ui.processor, param::id::distPreHp, 80.0f);
    setParameter (ui.processor, param::id::distPreLp, 12000.0f);
    setParameter (ui.processor, param::id::distDrive, 18.0f);
    setParameter (ui.processor, param::id::distTone, 2.5f);
    setParameter (ui.processor, param::id::distMix, 60.0f);
    setParameter (ui.processor, param::id::distOutput, -4.0f);
    setParameter (ui.processor, param::id::distBits, 8.5f);
    setParameter (ui.processor, param::id::distRate, 4000.0f);
    CHECK (page.findKnob (param::id::distPreHp)->getValueText() == "80,0 Hz");
    CHECK (page.findKnob (param::id::distPreLp)->getValueText() == "12,0 kHz");
    CHECK (page.findKnob (param::id::distDrive)->getValueText() == "18 dB");
    CHECK (page.findKnob (param::id::distTone)->getValueText() == "+2,5");
    CHECK (page.findKnob (param::id::distMix)->getValueText() == "60 %");
    CHECK (page.findKnob (param::id::distOutput)->getValueText() == juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "4 dB")));
    CHECK (page.findKnob (param::id::distBits)->getValueText() == "8,5");
    CHECK (page.findKnob (param::id::distRate)->getValueText() == "4,00 kHz");

    // Every control has its help text.
    for (int i = 0; i < ui::DistPanel::numKnobs; ++i)
        CHECK (page.getKnob (i).getTooltip().isNotEmpty());
    CHECK (page.getOversamplingSelector().getTooltip().isNotEmpty());
    for (int i = 0; i < 6; ++i)
    {
        cards.mouseMove (mouseEvent (cards, cards.getCardBounds (i).getCentre()));
        CHECK (cards.getTooltip().startsWith (param::distModeNames()[i]));
    }
}

TEST_CASE ("Distortion page: Bits works only in Bitcrusher and Frecuencia only in Downsample", "[ui][dist][phase4]")
{
    DistUi ui;
    auto& page = *ui.page;
    auto& bits = *page.findKnob (param::id::distBits);
    auto& rate = *page.findKnob (param::id::distRate);

    for (int m = 0; m < 6; ++m)
    {
        INFO ("mode " << m);
        setParameter (ui.processor, param::id::distType, (float) m);
        ui.pmEditor().refresh();
        CHECK (bits.isEnabled() == ((Mode) m == Mode::bitcrusher));
        CHECK (rate.isEnabled() == ((Mode) m == Mode::downsample));
        // The others always work.
        for (int i = 0; i < ui::DistPanel::numMainKnobs; ++i)
            CHECK (page.getKnob (i).isEnabled());
    }
}

TEST_CASE ("Distortion page: the transfer curve is the mode's curve with the drive", "[ui][dist][phase4]")
{
    DistUi ui;
    auto& curve = ui.page->getCurveView();
    const auto refresh = [&] { ui.pmEditor().refresh(); };

    SECTION ("Hard clip at drive 0 is the identity; with drive it flattens at 0 dBFS")
    {
        refresh();
        for (const auto x : { -1.0f, -0.5f, 0.0f, 0.3f, 1.0f })
            CHECK (curve.outputFor (x) == Catch::Approx (x).margin (1.0e-6));
        setParameter (ui.processor, param::id::distDrive, 12.0f);
        refresh();
        CHECK (curve.outputFor (0.1f) == Catch::Approx (0.1f * juce::Decibels::decibelsToGain (12.0f)).epsilon (1.0e-4));
        CHECK (curve.outputFor (0.5f) == 1.0f);
        CHECK (curve.outputFor (-0.5f) == -1.0f);
    }

    SECTION ("Rectificador is a V")
    {
        setParameter (ui.processor, param::id::distType, (float) Mode::rectifier);
        refresh();
        CHECK (curve.outputFor (0.0f) == Catch::Approx (0.0f).margin (1.0e-6));
        CHECK (curve.outputFor (-0.6f) == Catch::Approx (curve.outputFor (0.6f)));
        CHECK (curve.outputFor (0.6f) > 0.4f);
        CHECK (curve.pointFor (-1.0f).y == Catch::Approx (curve.pointFor (1.0f).y));
        CHECK (curve.pointFor (0.0f).y > curve.pointFor (1.0f).y + 40.0f);
    }

    SECTION ("Bitcrusher draws its steps: 2^bits + 1 levels, with the bits")
    {
        setParameter (ui.processor, param::id::distType, (float) Mode::bitcrusher);
        for (const auto b : { 2.0f, 3.0f })
        {
            setParameter (ui.processor, param::id::distBits, b);
            refresh();
            std::set<float> levels;
            for (int i = 0; i <= 2000; ++i)
                levels.insert (curve.outputFor (-1.0f + (float) i / 1000.0f));
            CHECK ((int) levels.size() == (1 << (int) b) + 1);
        }
    }

    SECTION ("Foldback folds back what goes past 0 dBFS")
    {
        setParameter (ui.processor, param::id::distType, (float) Mode::foldback);
        setParameter (ui.processor, param::id::distDrive, 6.0f); // × 1.995
        refresh();
        const auto g = juce::Decibels::decibelsToGain (6.0f);
        CHECK (curve.outputFor (0.25f) == Catch::Approx (0.25f * g).margin (1.0e-5));
        CHECK (curve.outputFor (0.75f) == Catch::Approx (2.0f - 0.75f * g).margin (1.0e-5)); // 1.5 folds to 0.5
        CHECK (curve.outputFor (1.0f) == Catch::Approx (2.0f - g).margin (1.0e-5));          // 2 folds to 0
    }

    SECTION ("Downsample: the clip it does before holding, and a note pointing at the waveform")
    {
        refresh();
        CHECK (curve.note().isEmpty());
        setParameter (ui.processor, param::id::distType, (float) Mode::downsample);
        refresh();
        CHECK (curve.note().contains ("forma de onda"));
        for (const auto x : { -0.7f, 0.0f, 0.4f })
            CHECK (curve.outputFor (x) == Catch::Approx (x).margin (1.0e-6));
    }

    // The path covers the whole input range, inside the display.
    const auto path = curve.makeCurvePath();
    CHECK (curve.getLocalBounds().toFloat().contains (path.getBounds()));
    CHECK (path.getBounds().getWidth() > (float) curve.getWidth() * 0.8f);
}

TEST_CASE ("Distortion waveform display: triggered on the input's rising zero crossing, one scale, frozen on silence",
           "[ui][dist][phase4]")
{
    ui::DistWaveView view;
    view.setSize (500, 176);
    view.setSampleRate (48000.0);
    CHECK (view.getWindowSamples() == 960); // 20 ms

    SECTION ("A steady tone stands still, whatever its phase when the frames arrive")
    {
        for (const auto phase : { 0.0, 1.0, 2.5, 4.0 })
        {
            INFO ("phase " << phase);
            view.clear();
            const auto frames = sineFrames (1600, 220.0, 48000.0, 0.5f, phase, 0.3f);
            view.push (frames.data(), (int) frames.size());
            REQUIRE (view.isTriggered());
            const auto& in = view.getShownInput();
            REQUIRE ((int) in.size() == 960);
            CHECK (in[0] > 0.0f);
            CHECK (in[0] < 0.5f * (float) (twoPi * 220.0 / 48000.0) + 1.0e-6f); // just after the crossing
            CHECK (in[1] > in[0]);
            // Same scale for both (answer 9): it fits the larger one, the input here.
            CHECK (view.getScale() == Catch::Approx (0.55f).margin (0.01));
            for (size_t i = 0; i < in.size(); ++i)
                CHECK (std::abs (view.getShownOutput()[i]) <= 0.3f);
        }
    }

    SECTION ("Silence keeps the last picture; sound replaces it")
    {
        const auto frames = sineFrames (1600, 300.0, 48000.0, 0.8f, 0.7, 1.0f);
        view.push (frames.data(), (int) frames.size());
        const auto before = view.getShownInput();
        const std::vector<dsp::dist::ScopeFrame> silence (2000);
        view.push (silence.data(), (int) silence.size());
        CHECK (view.getShownInput() == before);
        CHECK (view.getScale() == Catch::Approx (0.88f).margin (0.01));

        const auto quieter = sineFrames (1600, 300.0, 48000.0, 0.1f, 0.0, 1.0f);
        for (int i = 0; i < 20; ++i)
            view.push (quieter.data(), (int) quieter.size());
        CHECK (view.getShownInput() != before);
        // The scale zooms in to the new peak.
        CHECK (view.getScale() == Catch::Approx (0.11f).margin (0.01));
    }

    SECTION ("Noise around zero does not trigger on every tiny crossing")
    {
        // A low tone with a little noise: the trigger lands on the tone's crossing every time.
        juce::Random random (3);
        std::vector<dsp::dist::ScopeFrame> frames (4800);
        for (size_t i = 0; i < frames.size(); ++i)
        {
            const auto x = 0.5f * (float) std::sin (twoPi * 60.0 * (double) i / 48000.0 + 0.3)
                           + 0.01f * (random.nextFloat() * 2.0f - 1.0f);
            frames[i] = { x, x };
        }
        view.push (frames.data(), (int) frames.size());
        REQUIRE (view.isTriggered());
        const auto& in = view.getShownInput();
        // 10 samples later the tone has clearly risen.
        CHECK (in[10] > in[0] + 0.02f);
        CHECK (std::abs (in[0]) < 0.02f);
    }

    SECTION ("A new sample rate starts over")
    {
        const auto frames = sineFrames (1600, 300.0, 48000.0, 0.8f, 0.0, 1.0f);
        view.push (frames.data(), (int) frames.size());
        view.setSampleRate (96000.0);
        CHECK (view.getShownInput().empty());
        CHECK (view.getWindowSamples() == 1920);
    }
}

TEST_CASE ("Distortion page: the waveform shows what the heard distortion does to the audio", "[ui][dist][phase4]")
{
    DistUi ui;
    auto& wave = ui.page->getWaveView();
    setParameter (ui.processor, param::id::distDrive, 12.0f);

    ui.play (makeSine (2, 4800, 200.0, 48000.0, 0.5f));
    REQUIRE (wave.isTriggered());
    const auto& in = wave.getShownInput();
    const auto& out = wave.getShownOutput();
    REQUIRE ((int) in.size() == 960);

    auto inPeak = 0.0f, outPeak = 0.0f;
    for (size_t i = 0; i < in.size(); ++i)
    {
        inPeak = juce::jmax (inPeak, std::abs (in[i]));
        outPeak = juce::jmax (outPeak, std::abs (out[i]));
    }
    CHECK (inPeak == Catch::Approx (0.5f).margin (0.03));
    CHECK (outPeak == Catch::Approx (1.0f).margin (0.06)); // +12 dB into Hard clip: flat tops at 0 dBFS
    CHECK (wave.getScale() == Catch::Approx (1.1f * outPeak).margin (0.02));

    // Silence afterwards: the picture stays.
    const auto before = in;
    ui.play (juce::AudioBuffer<float> (2, 9600));
    ui.play (juce::AudioBuffer<float> (2, 9600));
    CHECK (wave.getShownInput() == before);

    // While another page is shown the frames are thrown away, never piled up.
    ui.pmEditor().selectModule (ModuleId::eq);
    ui.play (makeSine (2, 4800, 200.0, 48000.0, 0.2f));
    CHECK (ui.processor.getEngine().getDistortionScope().getFrames().getNumReady() == 0);
    ui.pmEditor().selectModule (ModuleId::distortion);
    CHECK (wave.getShownInput() == before);
}

TEST_CASE ("Distortion page: the header and the chain row show the mode", "[ui][dist][phase4]")
{
    DistUi ui;
    const auto dot = juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "));
    CHECK (ui.page->subtitle() == "Modo Hard clip" + dot + "banda completa");
    setParameter (ui.processor, param::id::distType, (float) Mode::rectifier);
    ui.pmEditor().refresh();
    CHECK (ui.page->subtitle() == "Modo Rectificador" + dot + "banda completa");
    auto& chain = ui.pmEditor().getChainPanel();
    CHECK (chain.getStatusText (ModuleId::distortion) == "Rectificador");
}
