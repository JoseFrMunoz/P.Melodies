// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 3 interface tests: the saturation page (layout, controls bound to the selected band),
// adding and removing bands, crossovers with their limits, drive and level from the display,
// the wheel, typed crossovers, solo of several bands, the style grid and the chain row.

#include "TestHelpers.h"

#include "PluginEditor.h"
#include "ui/sat/SatBandPopup.h"
#include "ui/sat/SatPanel.h"
#include "ui/sat/ModulationTargets.h"
#include "ui/theme/LookAndFeel.h"
#include "core/SatModulationStore.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace pm;
using namespace pmtest;
using param::SatField;
using dsp::sat::Style;

namespace
{
/** An editor at its real size, with the saturation page shown. */
struct SatUi
{
    SatUi()
    {
        prepareProcessor (processor, 48000.0, 512, 2);
        editor.reset (processor.createEditorAndMakeActive());
        pmEditor().selectModule (ModuleId::saturation);
        page = &pmEditor().getModulePanel().getSatPanel();
        page->refresh();
    }
    ~SatUi()
    {
        if (editor != nullptr)
            processor.editorBeingDeleted (editor.get());
    }

    PMelodiesEditor& pmEditor() { return dynamic_cast<PMelodiesEditor&> (*editor); }
    ui::SatController& controller() { return page->getController(); }
    ui::SatDisplay& display() { return page->getDisplay(); }
    float value (const juce::String& id)
    {
        auto* p = processor.getState().getParameter (id);
        return p->convertFrom0to1 (p->getValue());
    }
    float band (int b, SatField field) { return value (param::satBandId (b, field)); }

    PMelodiesProcessor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    ui::SatPanel* page = nullptr;
};

juce::MouseEvent mouseEvent (juce::Component& c, juce::Point<float> position, juce::ModifierKeys mods = {})
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), position, mods, juce::MouseInputSource::defaultPressure,
             0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, position, now, 1, false };
}

/** A real click (down and up inside), so the button's listeners run synchronously. */
void click (juce::Button& b)
{
    const auto centre = b.getLocalBounds().getCentre().toFloat();
    auto& component = static_cast<juce::Component&> (b); // the Button overrides are protected
    component.mouseDown (mouseEvent (b, centre));
    component.mouseUp (mouseEvent (b, centre));
}

void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods = {})
{
    c.mouseDown (mouseEvent (c, from, mods));
    c.mouseDrag (mouseEvent (c, (from + to) * 0.5f, mods));
    c.mouseDrag (mouseEvent (c, to, mods));
    c.mouseUp (mouseEvent (c, to, mods));
}
} // namespace

TEST_CASE ("Saturation page: laid out as design 03, inside the panel and without overlaps", "[ui][sat][phase3]")
{
    SatUi ui;
    auto& page = *ui.page;
    REQUIRE (page.isVisible());
    CHECK_FALSE (ui.pmEditor().getModulePanel().getEqPanel().isVisible());
    CHECK_FALSE (ui.pmEditor().getModulePanel().getCompPanel().isVisible());

    std::vector<juce::Component*> parts { &page.getOversamplingSelector(), &page.getAddButton(),
                                          &page.getDisplay(), &page.getStyleButton(), &page.getSoloButton(),
                                          page.getBypassButton() };
    for (const auto field : { SatField::drive, SatField::mix, SatField::feedback, SatField::feedbackFrequency, SatField::dynamics,
                              SatField::level, SatField::low, SatField::mid, SatField::high, SatField::presence })
        parts.push_back (page.getKnob (field));

    for (size_t i = 0; i < parts.size(); ++i)
    {
        REQUIRE (parts[i] != nullptr);
        INFO (parts[i]->getTitle() << " " << parts[i]->getBounds().toString());
        CHECK (page.getLocalBounds().contains (parts[i]->getBounds()));
        CHECK_FALSE (parts[i]->getBounds().isEmpty());
        for (size_t j = i + 1; j < parts.size(); ++j)
            CHECK_FALSE (parts[i]->getBounds().intersects (parts[j]->getBounds()));
    }

    CHECK (page.getDisplay().getHeight() == ui::SatPanel::displayHeight);
    CHECK (page.subtitle() == "1 de 6 bandas");
    CHECK (page.chainStatus() == "1 banda");
}

TEST_CASE ("Saturation page: + Banda splits the selected band and the new one copies it", "[ui][sat][phase3]")
{
    SatUi ui;
    auto& c = ui.controller();
    c.setValue (0, SatField::drive, 6.0f);
    c.setValue (0, SatField::style, (float) Style::tubeWarm);

    ui.page->getAddButton().onClick();
    ui.page->refresh();
    REQUIRE (c.getNumBands() == 2);
    CHECK (c.getSelectedBand() == 1);
    // In the middle of 20 Hz … 20 kHz, in octaves.
    CHECK (c.getCrossovers()[0] == Catch::Approx (std::sqrt (20.0 * 20000.0)).epsilon (1.0e-3));
    CHECK (ui.band (1, SatField::drive) == Catch::Approx (6.0f));
    CHECK (ui.band (1, SatField::style) == Catch::Approx ((float) Style::tubeWarm));
    CHECK (ui.page->chainStatus() == "2 bandas");
    CHECK (ui.page->getKnob (SatField::drive)->getParameter().getParameterID() == "satB2Drive");

    // Split the first band: band 2 moves up to slot 3 with its settings.
    c.setValue (1, SatField::drive, 12.0f);
    c.setSelectedBand (0);
    c.setValue (0, SatField::drive, 3.0f);
    REQUIRE (c.addBand() == 1);
    CHECK (c.getNumBands() == 3);
    CHECK (ui.band (1, SatField::drive) == Catch::Approx (3.0f));
    CHECK (ui.band (2, SatField::drive) == Catch::Approx (12.0f));
    CHECK (c.getCrossovers()[0] == Catch::Approx (std::sqrt (20.0 * std::sqrt (20.0 * 20000.0))).epsilon (1.0e-3));
    CHECK (c.getCrossovers()[1] == Catch::Approx (std::sqrt (20.0 * 20000.0)).epsilon (1.0e-3));

    // Up to six; then the button is disabled.
    while (c.getNumBands() < sat::maxBands)
        REQUIRE (c.addBand() >= 0);
    ui.page->refresh();
    CHECK_FALSE (ui.page->getAddButton().isEnabled());
    CHECK (c.addBand() == -1);
    for (int j = 1; j < sat::maxBands - 1; ++j)
        CHECK (c.getCrossovers()[(size_t) j] / c.getCrossovers()[(size_t) (j - 1)] >= std::pow (2.0, 1.0 / 3.0) * 0.999);
}

TEST_CASE ("Saturation page: a band too narrow to split makes + Banda split the widest one", "[ui][sat][phase3]")
{
    SatUi ui;
    auto& c = ui.controller();
    setParameter (ui.processor, param::id::satBands, 2.0f); // 3 bands
    setParameter (ui.processor, param::satCrossoverId (1), 1000.0f);
    setParameter (ui.processor, param::satCrossoverId (2), 1400.0f); // band 2: half an octave
    c.setSelectedBand (1);
    REQUIRE (c.addBand() >= 0);
    CHECK (c.getNumBands() == 4);
    // The widest was the first one (20 Hz … 1 kHz): it was split, the narrow one is intact.
    CHECK (c.getCrossovers()[0] == Catch::Approx (std::sqrt (20.0 * 1000.0)).epsilon (1.0e-3));
    CHECK (c.getCrossovers()[1] == Catch::Approx (1000.0).epsilon (1.0e-3));
    CHECK (c.getCrossovers()[2] == Catch::Approx (1400.0).epsilon (1.0e-3));
}

TEST_CASE ("Saturation page: removing a band lets its neighbour take its place", "[ui][sat][phase3]")
{
    SatUi ui;
    auto& c = ui.controller();
    setParameter (ui.processor, param::id::satBands, 3.0f); // 4 bands
    for (int j = 0; j < 3; ++j)
        setParameter (ui.processor, param::satCrossoverId (j + 1), std::array<float, 3> { 100.0f, 1000.0f, 5000.0f }[(size_t) j]);
    for (int b = 0; b < 4; ++b)
        c.setValue (b, SatField::drive, (float) (b + 1));

    SECTION ("A middle band: the one below grows up to the next crossover")
    {
        c.removeBand (1);
        CHECK (c.getNumBands() == 3);
        CHECK (c.getCrossovers()[0] == Catch::Approx (1000.0).epsilon (1.0e-3));
        CHECK (c.getCrossovers()[1] == Catch::Approx (5000.0).epsilon (1.0e-3));
        CHECK (ui.band (0, SatField::drive) == Catch::Approx (1.0f));
        CHECK (ui.band (1, SatField::drive) == Catch::Approx (3.0f));
        CHECK (ui.band (2, SatField::drive) == Catch::Approx (4.0f));
        CHECK (c.getSelectedBand() == 0);
    }

    SECTION ("The first band: the second one grows down to 20 Hz")
    {
        c.removeBand (0);
        CHECK (c.getNumBands() == 3);
        CHECK (c.getCrossovers()[0] == Catch::Approx (1000.0).epsilon (1.0e-3));
        CHECK (ui.band (0, SatField::drive) == Catch::Approx (2.0f));
    }

    SECTION ("The last band, with the Supr key on the display")
    {
        c.setSelectedBand (3);
        CHECK (ui.display().keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)));
        CHECK (c.getNumBands() == 3);
        CHECK (c.getCrossovers()[1] == Catch::Approx (1000.0).epsilon (1.0e-3));
        CHECK (ui.band (2, SatField::drive) == Catch::Approx (3.0f));
    }

    SECTION ("With the × of the band's mini panel")
    {
        auto& d = ui.display();
        d.mouseMove (mouseEvent (d, d.bandArea (2).getCentre()));
        REQUIRE (d.getPopup().getBand() == 2);
        click (d.getPopup().getRemoveButton());
        CHECK (c.getNumBands() == 3);
        CHECK (ui.band (2, SatField::drive) == Catch::Approx (4.0f));
        CHECK (d.getPopup().getBand() == c.getSelectedBand()); // back on the selected band
    }

    SECTION ("Solo follows the bands that move")
    {
        c.setSoloed (3, true);
        c.removeBand (1);
        CHECK (c.isSoloed (2));
        CHECK_FALSE (c.isSoloed (3));
    }

    SECTION ("The last band cannot go")
    {
        for (int i = 0; i < 3; ++i)
            c.removeBand (0);
        CHECK (c.getNumBands() == 1);
        CHECK_FALSE (c.canRemoveBand());
        c.removeBand (0);
        CHECK (c.getNumBands() == 1);
        CHECK_FALSE (ui.display().keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)));
    }
}

TEST_CASE ("Saturation page: adding and removing bands carries the modulation along", "[ui][sat][mod][phase3]")
{
    using namespace sat::mod;
    SatUi ui;
    auto& c = ui.controller();
    setParameter (ui.processor, param::id::satBands, 2.0f); // 3 bands
    auto& store = ui.processor.getSatModulation();
    store.edit ([] (Settings& m)
    {
        const auto ef = m.addSource (false);
        m.followers[0].input = bandInput (2);
        m.connect (ef, Target::forBand (1, BandTarget::drive));
        m.connect (ef, Target::forBand (2, BandTarget::level));
        m.connect (ef, Target::forCrossover (1));
    });

    c.setSelectedBand (1);
    REQUIRE (c.addBand() == 2);
    {
        const auto& m = store.get();
        CHECK (m.followers[0].input == bandInput (3));
        CHECK (m.findSlot (0, Target::forBand (1, BandTarget::drive)) >= 0);
        CHECK (m.findSlot (0, Target::forBand (2, BandTarget::drive)) >= 0); // the new band copies band 2
        CHECK (m.findSlot (0, Target::forBand (3, BandTarget::level)) >= 0);
        CHECK (m.findSlot (0, Target::forCrossover (2)) >= 0);
    }

    c.removeBand (3);
    {
        const auto& m = store.get();
        CHECK (m.followers[0].input == bandInput (2)); // heard the removed band: now its heir
        CHECK (m.findSlot (0, Target::forBand (3, BandTarget::level)) < 0);
        CHECK (m.findSlot (0, Target::forCrossover (2)) < 0);
        CHECK (m.findSlot (0, Target::forBand (2, BandTarget::drive)) >= 0);
    }
}

TEST_CASE ("Saturation page: crossovers drag, stay 1/3 octave apart and can be typed", "[ui][sat][phase3]")
{
    SatUi ui;
    auto& c = ui.controller();
    auto& d = ui.display();
    setParameter (ui.processor, param::id::satBands, 2.0f); // 3 bands
    setParameter (ui.processor, param::satCrossoverId (1), 200.0f);
    setParameter (ui.processor, param::satCrossoverId (2), 2500.0f);
    ui.page->refresh();

    // Drag the first one by its frequency to 600 Hz.
    const auto label = d.crossoverLabel (0).getCentre();
    drag (d, label, { label.x + d.xForFrequency (600.0) - d.xForFrequency (200.0), label.y });
    CHECK (c.getCrossovers()[0] == Catch::Approx (600.0).epsilon (0.02));

    // By the line, anywhere along it: past the second one, it stops 1/3 octave below it.
    const auto top = juce::Point<float> (d.xForFrequency (600.0), 12.0f);
    drag (d, top, { d.xForFrequency (8000.0), top.y });
    CHECK (c.getCrossovers()[0] == Catch::Approx (2500.0 / std::pow (2.0, 1.0 / 3.0)).epsilon (1.0e-3));

    // Typed: double click on the line, then the value.
    d.mouseDoubleClick (mouseEvent (d, { d.xForFrequency (2500.0), 30.0f }));
    CHECK (d.isTypingCrossover());
    d.applyTypedCrossover (1, "5 kHz");
    CHECK (c.getCrossovers()[1] == Catch::Approx (5000.0).epsilon (1.0e-3));
    d.applyTypedCrossover (1, "40000");
    CHECK (c.getCrossovers()[1] == Catch::Approx (c.topFrequency()).epsilon (1.0e-3));
    d.applyTypedCrossover (1, "no es un número");
    CHECK (c.getCrossovers()[1] == Catch::Approx (c.topFrequency()).epsilon (1.0e-3));
}

TEST_CASE ("Saturation page: each crossover has its own slope button, as in Saturn 2", "[ui][sat][phase3]")
{
    SatUi ui;
    auto& c = ui.controller();
    auto& d = ui.display();
    const auto slopeParameter = [&ui] (int j) { return juce::roundToInt (ui.value (param::satCrossoverSlopeId (j + 1))); };

    // No slope selector in the header any more: one button in the middle of each crossover line.
    setParameter (ui.processor, param::id::satBands, 2.0f); // 3 bands
    setParameter (ui.processor, param::satCrossoverId (1), 200.0f);
    setParameter (ui.processor, param::satCrossoverId (2), 2500.0f);
    ui.page->refresh();
    for (int j = 0; j < 2; ++j)
    {
        const auto button = d.slopeButton (j);
        CHECK (button.getCentreX() == Catch::Approx (d.xForFrequency (c.getCrossovers()[(size_t) j])));
        CHECK (d.getLocalBounds().toFloat().contains (button));
        CHECK (d.slopeButtonAt (button.getCentre()) == j);
        CHECK (c.getSlopeIndex (j) == dsp::sat::defaultSlopeIndex);
    }
    CHECK (d.slopeButtonAt ({ d.xForFrequency (700.0), d.slopeButton (0).getCentreY() }) == -1);

    // Its menu: the four slopes, the current one ticked; choosing one changes only that crossover.
    auto menu = d.buildSlopeMenu (1);
    auto items = 0, ticked = 0;
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        if (it.getItem().itemID > 0)
        {
            ++items;
            ticked += it.getItem().isTicked ? 1 : 0;
        }
    CHECK (items == 4);
    CHECK (ticked == 1);
    d.handleSlopeMenuResult (1, 4); // 48 dB/oct
    CHECK (slopeParameter (1) == 3);
    CHECK (slopeParameter (0) == dsp::sat::defaultSlopeIndex);
    d.handleSlopeMenuResult (1, 0); // dismissed: nothing changes
    CHECK (slopeParameter (1) == 3);
    CHECK_FALSE (d.isSlopeMenuOpen());

    // The wheel over the button steps through the slopes and stops at the ends.
    const auto over = d.slopeButton (0).getCentre();
    juce::MouseWheelDetails notch {};
    notch.deltaY = -1.0f;
    for (int i = 0; i < 5; ++i)
        d.mouseWheelMove (mouseEvent (d, over), notch);
    CHECK (slopeParameter (0) == 0);
    notch.deltaY = 1.0f;
    d.mouseWheelMove (mouseEvent (d, over), notch);
    CHECK (slopeParameter (0) == 1);
    CHECK (ui.band (0, SatField::drive) == 0.0f); // the wheel did not touch the band's drive

    // Dragging the button sideways moves its crossover (and opens no menu).
    drag (d, over, { d.xForFrequency (400.0), over.y });
    CHECK (c.getCrossovers()[0] == Catch::Approx (400.0).epsilon (0.02));
    CHECK_FALSE (d.isSlopeMenuOpen());
    CHECK (slopeParameter (0) == 1);

    // The tooltip names the crossover and its slope.
    d.mouseMove (mouseEvent (d, d.slopeButton (1).getCentre()));
    CHECK (d.getTooltip().startsWith (juce::String (juce::CharPointer_UTF8 ("Crossover 2 \xc2\xb7 48 dB/oct"))));
    d.mouseMove (mouseEvent (d, { d.xForFrequency (2500.0), 20.0f }));
    CHECK (d.getTooltip().startsWith ("Crossover 2"));

    // The slopes move with their crossovers when bands come and go.
    c.setSelectedBand (0);
    REQUIRE (c.addBand() == 1); // 200 Hz (12 dB/oct) and 2,5 kHz (48) move up; the new one copies the one above
    CHECK (slopeParameter (0) == 1);
    CHECK (slopeParameter (1) == 1);
    CHECK (slopeParameter (2) == 3);
    c.setSlopeIndex (0, 0);
    c.removeBand (1); // its lower crossover goes; the others move down with their slopes
    CHECK (c.getNumBands() == 3);
    CHECK (slopeParameter (0) == 1);
    CHECK (slopeParameter (1) == 3);

    // The audio uses them: the engine's snapshot has each crossover's slope.
    REQUIRE (ui.processor.getState().getParameter (param::satCrossoverSlopeId (5)) != nullptr);
}

TEST_CASE ("Saturation page: drive and level from the display, and the wheel", "[ui][sat][phase3]")
{
    SatUi ui;
    auto& c = ui.controller();
    auto& d = ui.display();
    setParameter (ui.processor, param::id::satBands, 1.0f); // 2 bands
    setParameter (ui.processor, param::satCrossoverId (1), 1000.0f);
    ui.page->refresh();

    // Dragging up inside band 2 (away from its level handle) selects it and raises its drive:
    // 24 dB in 200 px.
    const auto inBand2 = d.bandArea (1).getCentre().translated (60.0f, 40.0f);
    drag (d, inBand2, inBand2.translated (0.0f, -50.0f));
    CHECK (c.getSelectedBand() == 1);
    CHECK (ui.band (1, SatField::drive) == Catch::Approx (6.0f).margin (0.05));
    CHECK (ui.band (0, SatField::drive) == 0.0f);

    // Fine with Shift: a tenth.
    drag (d, inBand2, inBand2.translated (0.0f, -50.0f), juce::ModifierKeys::shiftModifier);
    CHECK (ui.band (1, SatField::drive) == Catch::Approx (6.6f).margin (0.05));

    // Wheel: 0.5 dB steps (rounded to them), Shift 0.1 dB.
    d.wheel (1, 1.0f, false);
    CHECK (ui.band (1, SatField::drive) == Catch::Approx (7.0f).margin (0.01));
    d.wheel (1, -1.0f, true);
    CHECK (ui.band (1, SatField::drive) == Catch::Approx (6.9f).margin (0.01));
    for (int i = 0; i < 100; ++i)
        d.wheel (0, -1.0f, false);
    CHECK (ui.band (0, SatField::drive) == 0.0f);

    // The handle of the selected band's line: level.
    const auto handle = d.levelHandle (1);
    const auto dbPerPixel = 48.0f / (d.yForLevel (-24.0f) - d.yForLevel (24.0f));
    drag (d, handle, handle.translated (0.0f, 6.0f / dbPerPixel));
    CHECK (ui.band (1, SatField::level) == Catch::Approx (-6.0f).margin (0.1));
    CHECK (ui.band (1, SatField::drive) == Catch::Approx (6.9f).margin (0.01)); // untouched by the level drag
}

TEST_CASE ("Saturation page: each band has a mini panel at the top, as in the EQ", "[ui][sat][phase3]")
{
    // P.P.'s review of 2026-12-21: style, then solo and bypass to the right of the name, × and the values.
    SatUi ui;
    auto& c = ui.controller();
    auto& d = ui.display();
    auto& popup = d.getPopup();
    setParameter (ui.processor, param::id::satBands, 2.0f); // 3 bands
    setParameter (ui.processor, param::satCrossoverId (1), 200.0f);
    setParameter (ui.processor, param::satCrossoverId (2), 2000.0f);
    c.setValue (2, SatField::style, (float) Style::ampCrunch);
    c.setValue (2, SatField::drive, 6.5f);
    c.setValue (2, SatField::level, -1.0f);
    c.setSelectedBand (0);
    ui.page->refresh();

    // Away from the display it shows the selected band; over a band, that band.
    REQUIRE (popup.isVisible());
    CHECK (popup.getBand() == 0);
    d.mouseMove (mouseEvent (d, d.bandArea (2).getCentre()));
    REQUIRE (popup.getBand() == 2);

    const auto card = popup.getCardBoundsInParent();
    CHECK (d.getLocalBounds().contains (card));
    CHECK (std::abs ((float) card.getX() - (d.bandArea (2).getX() + ui::SatBandPopup::margin)) <= 1.0f);
    CHECK ((float) card.getBottom() < d.yForLevel (sat::maxLevelDb)); // it never covers a level line

    // Solo and bypass to the right of the name, × at the end; nothing overlaps, all inside the card.
    auto& style = popup.getStyleButton();
    auto& solo = popup.getSoloButton();
    auto& bypass = popup.getBypassButton();
    auto& remove = popup.getRemoveButton();
    const std::array<juce::Component*, 4> row { &style, &solo, &bypass, &remove };
    for (size_t i = 0; i < row.size(); ++i)
    {
        CHECK (popup.getLocalBounds().contains (row[i]->getBounds()));
        if (i > 0)
            CHECK (row[i]->getX() >= row[i - 1]->getRight());
    }
    CHECK (style.getTitle().contains ("Amp crunch"));
    CHECK (popup.getValueTexts()[0] == "Drive 6,5 dB");
    CHECK (popup.getValueTexts()[1] == juce::String (juce::CharPointer_UTF8 ("Nivel \xe2\x88\x92" "1,0 dB")));
    for (auto* button : { static_cast<juce::Button*> (&style), static_cast<juce::Button*> (&solo),
                          static_cast<juce::Button*> (&bypass), static_cast<juce::Button*> (&remove) })
        CHECK (button->getTooltip().isNotEmpty());

    SECTION ("Solo: a click toggles it, holding it is momentary")
    {
        solo.press (0.0);
        solo.release (0.1);
        CHECK (c.isSoloed (2));
        solo.press (1.0);
        solo.release (1.1);
        CHECK_FALSE (c.isSoloed (2));
        solo.press (2.0);
        CHECK (c.isSoloed (2));
        solo.release (3.0);
        CHECK_FALSE (c.isSoloed (2));
        CHECK (c.getSelectedBand() == 0); // solo does not change the selection
    }

    SECTION ("Bypass, saved as the band's parameter")
    {
        click (bypass);
        CHECK (ui.band (2, SatField::bypass) == 1.0f);
        click (bypass);
        CHECK (ui.band (2, SatField::bypass) == 0.0f);
    }

    SECTION ("The style button selects the band and opens the grid under it")
    {
        click (style);
        CHECK (c.getSelectedBand() == 2);
        REQUIRE (ui.page->isStyleMenuOpen());
        const auto menu = ui.page->getStyleMenu()->getBounds();
        const auto button = style.getBounds() + popup.getPosition() + d.getPosition();
        CHECK (ui.page->getLocalBounds().contains (menu));
        CHECK (menu.getY() >= button.getBottom());
        auto* grid = ui.page->getStyleMenu();
        grid->mouseUp (mouseEvent (*grid, grid->itemBounds (Style::tubeWarm).getCentre()));
        CHECK (ui.band (2, SatField::style) == Catch::Approx ((float) Style::tubeWarm));
    }

    SECTION ("Drive and level can be typed, inside their ranges")
    {
        popup.applyTyped (SatField::drive, "7,5");
        CHECK (ui.band (2, SatField::drive) == Catch::Approx (7.5f));
        popup.applyTyped (SatField::level, juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "3 dB")));
        CHECK (ui.band (2, SatField::level) == Catch::Approx (-3.0f));
        popup.applyTyped (SatField::drive, "99");
        CHECK (ui.band (2, SatField::drive) == Catch::Approx (sat::maxDriveDb));
        popup.applyTyped (SatField::drive, "abc");
        CHECK (ui.band (2, SatField::drive) == Catch::Approx (sat::maxDriveDb));

        // A double click on a value opens its editor, and the panel stays on the band meanwhile.
        popup.mouseDoubleClick (mouseEvent (popup, popup.valueArea (SatField::level).getCentre().toFloat()));
        CHECK (popup.isTyping());
        d.mouseMove (mouseEvent (d, d.bandArea (0).getCentre()));
        CHECK (popup.getBand() == 2);
    }

    SECTION ("The wheel over the panel changes the band's drive")
    {
        juce::MouseWheelDetails wheel {};
        wheel.deltaY = 1.0f;
        popup.mouseWheelMove (mouseEvent (popup, card.getCentre().toFloat() - popup.getPosition().toFloat()), wheel);
        CHECK (ui.band (2, SatField::drive) == Catch::Approx (7.0f));
    }

    SECTION ("The pointer can move onto the panel; leaving the display, it goes back to the selected band")
    {
        d.mouseExit (mouseEvent (d, card.getCentre().toFloat()));
        CHECK (popup.isHovered());
        CHECK (popup.getBand() == 2);
        popup.setHovered (false, { -10.0f, -10.0f });
        CHECK (popup.getBand() == 0);
    }

    SECTION ("With one band, × is off")
    {
        c.removeBand (2);
        c.removeBand (1);
        ui.page->refresh();
        d.mouseMove (mouseEvent (d, d.bandArea (0).getCentre()));
        CHECK_FALSE (popup.getRemoveButton().isEnabled());
    }
}

TEST_CASE ("Saturation page: a double click in a band adds a band right there", "[ui][sat][phase3]")
{
    // P.P.'s review of 2026-12-21; the new band copies the one it splits, as with + Banda.
    SatUi ui;
    auto& c = ui.controller();
    auto& d = ui.display();
    c.setValue (0, SatField::drive, 5.0f);
    c.setValue (0, SatField::style, (float) Style::tubeWarm);
    const auto y = d.yForLevel (-12.0f); // away from the slope buttons and the level handle
    const auto doubleClick = [&] (double hz)
    {
        const auto at = juce::Point<float> (d.xForFrequency (hz), y);
        d.mouseDown (mouseEvent (d, at));
        d.mouseUp (mouseEvent (d, at));
        d.mouseDoubleClick (mouseEvent (d, at));
    };

    doubleClick (1000.0);
    REQUIRE (c.getNumBands() == 2);
    CHECK (c.getCrossovers()[0] == Catch::Approx (1000.0).epsilon (0.01));
    CHECK (c.getSelectedBand() == 1);
    CHECK (ui.band (1, SatField::drive) == Catch::Approx (5.0f));
    CHECK (ui.band (1, SatField::style) == Catch::Approx ((float) Style::tubeWarm));
    CHECK (ui.band (0, SatField::drive) == Catch::Approx (5.0f));

    // Between two crossovers, and kept 1/3 octave from the band's edges.
    doubleClick (100.0);
    REQUIRE (c.getNumBands() == 3);
    CHECK (c.getCrossovers()[0] == Catch::Approx (100.0).epsilon (0.01));
    CHECK (c.getCrossovers()[1] == Catch::Approx (1000.0).epsilon (0.01));
    CHECK (c.getSelectedBand() == 1);

    doubleClick (21.0);
    REQUIRE (c.getNumBands() == 4);
    CHECK (c.getCrossovers()[0] == Catch::Approx (20.0 * std::pow (2.0, 1.0 / 3.0)).epsilon (0.001));

    // A band too narrow to split: nothing happens.
    doubleClick (22.0);
    CHECK (c.getNumBands() == 4);

    // On a crossover the double click types its frequency; on a slope button, nothing.
    const auto line = juce::Point<float> (d.xForFrequency (c.getCrossovers()[2]), y);
    d.mouseDoubleClick (mouseEvent (d, line));
    CHECK (d.isTypingCrossover());
    CHECK (c.getNumBands() == 4);
    d.mouseDoubleClick (mouseEvent (d, d.slopeButton (1).getCentre()));
    CHECK (c.getNumBands() == 4);

    // Up to 6 bands.
    doubleClick (5000.0);
    doubleClick (12000.0);
    REQUIRE (c.getNumBands() == 6);
    doubleClick (300.0);
    CHECK (c.getNumBands() == 6);
}

TEST_CASE ("Saturation page: solo of several bands, toggled or held, cleared when the window closes", "[ui][sat][phase3]")
{
    SatUi ui;
    auto& c = ui.controller();
    setParameter (ui.processor, param::id::satBands, 2.0f); // 3 bands
    ui.page->refresh();
    auto& solo = ui.page->getSoloButton();

    c.setSelectedBand (0);
    ui.page->refresh();
    solo.press (0.0);
    solo.release (0.1); // a click: stays on
    CHECK (ui.processor.getSaturationSoloMask() == 1u);

    c.setSelectedBand (2);
    ui.page->refresh();
    CHECK_FALSE (solo.isOn());
    solo.press (1.0);
    solo.release (1.1);
    CHECK (ui.processor.getSaturationSoloMask() == 0b101u);

    c.setSelectedBand (1);
    ui.page->refresh();
    solo.press (2.0); // held: only while pressed
    CHECK (ui.processor.getSaturationSoloMask() == 0b111u);
    solo.release (3.0);
    CHECK (ui.processor.getSaturationSoloMask() == 0b101u);

    // The engine gets it with the parameters.
    CHECK (ui.processor.getSaturationSoloMask() == 0b101u);

    // Solo is not a parameter: it is not saved, and closing the window turns it off.
    juce::MemoryBlock state;
    ui.processor.getStateInformation (state);
    CHECK_FALSE (state.toString().contains ("Solo"));
    ui.processor.editorBeingDeleted (ui.editor.get());
    ui.editor.reset();
    CHECK (ui.processor.getSaturationSoloMask() == 0u);
}

TEST_CASE ("Saturation page: the style grid chooses the selected band's style", "[ui][sat][phase3]")
{
    SatUi ui;
    auto& page = *ui.page;
    CHECK_FALSE (page.isStyleMenuOpen());
    page.getStyleButton().onClick();
    REQUIRE (page.isStyleMenuOpen());
    auto* menu = page.getStyleMenu();
    REQUIRE (menu != nullptr);
    CHECK (menu->getSelected() == Style::tapeWarm);
    CHECK (page.getLocalBounds().contains (menu->getBounds()));

    // Every style has its own cell inside the grid.
    for (int s = 0; s < dsp::sat::numStyles; ++s)
    {
        const auto cell = menu->itemBounds ((Style) s);
        CHECK (menu->getLocalBounds().toFloat().contains (cell));
        CHECK (menu->styleAt (cell.getCentre()) == s);
    }

    const auto crunch = menu->itemBounds (Style::ampCrunch).getCentre();
    menu->mouseUp (mouseEvent (*menu, crunch));
    CHECK (ui.band (0, SatField::style) == Catch::Approx ((float) Style::ampCrunch));
    CHECK_FALSE (page.isStyleMenuOpen());
    page.refresh();
    CHECK (page.getStyleButton().getButtonText() == "Amp crunch");

    // Esc closes it without changing anything.
    page.openStyleMenu();
    CHECK (page.getStyleMenu()->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (page.isStyleMenuOpen());
    CHECK (ui.band (0, SatField::style) == Catch::Approx ((float) Style::ampCrunch));

    // Names of the grid.
    CHECK (ui::styleFamilyName (dsp::sat::Family::tube) == juce::String (juce::CharPointer_UTF8 ("V\xc3\xa1lvula")));
    CHECK (ui::styleVariantName (Style::transformerThick) == "Grueso");
    CHECK (param::satStyleNames().size() == dsp::sat::numStyles);
}

TEST_CASE ("Saturation page: the controls follow the selected band", "[ui][sat][phase3]")
{
    SatUi ui;
    auto& c = ui.controller();
    setParameter (ui.processor, param::id::satBands, 1.0f);
    c.setValue (1, SatField::bypass, 1.0f);
    c.setSelectedBand (1);
    ui.page->refresh();

    CHECK (ui.page->getShownBand() == 1);
    for (const auto field : { SatField::drive, SatField::mix, SatField::feedback, SatField::feedbackFrequency, SatField::dynamics,
                              SatField::level, SatField::low, SatField::mid, SatField::high, SatField::presence })
        CHECK (ui.page->getKnob (field)->getParameter().getParameterID() == param::satBandId (1, field));
    CHECK (ui.page->getBypassButton()->getToggleState());

    click (*ui.page->getBypassButton());
    CHECK (ui.band (1, SatField::bypass) == 0.0f);

    // The knob texts as in the design.
    c.setValue (1, SatField::drive, 6.5f);
    c.setValue (1, SatField::level, -1.0f);
    c.setValue (1, SatField::low, 1.0f);
    c.setValue (1, SatField::feedbackFrequency, 1200.0f);
    CHECK (ui.page->getKnob (SatField::drive)->getValueText() == "6,5 dB");
    CHECK (ui.page->getKnob (SatField::level)->getValueText() == juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "1,0 dB")));
    CHECK (ui.page->getKnob (SatField::low)->getValueText() == "+1,0");
    CHECK (ui.page->getKnob (SatField::feedbackFrequency)->getValueText().startsWith ("1,2"));
}

TEST_CASE ("Saturation page: a drive set in the display changes the sound", "[ui][sat][phase3]")
{
    SatUi ui;
    const auto input = makeSine (2, 24000, 1000.0, 48000.0, 0.5f);
    const auto clean = runProcessor (ui.processor, input, blockSizes (24000, 512, 512));

    auto& d = ui.display();
    const auto inBand = d.bandArea (0).getCentre().translated (80.0f, 60.0f); // away from the level handle
    drag (d, inBand, inBand.translated (0.0f, -150.0f)); // 18 dB
    REQUIRE (ui.band (0, SatField::drive) > 17.0f);

    const auto driven = runProcessor (ui.processor, input, blockSizes (24000, 512, 512));
    auto difference = 0.0f;
    for (int i = 12000; i < 24000; ++i)
        difference = juce::jmax (difference, std::abs (driven.getSample (0, i) - clean.getSample (0, i)));
    CHECK (difference > 0.01f);
}

//==============================================================================
// Modulation (designs 08, §12 «Saturación: modulación»): the row, the menu and the editors.

namespace
{
template <typename Fn>
void forEachChild (juce::Component& root, Fn&& fn)
{
    for (auto* child : root.getChildren())
    {
        fn (*child);
        forEachChild (*child, fn);
    }
}

void clickAt (juce::Component& c, juce::Point<float> position, juce::ModifierKeys mods = {})
{
    c.mouseDown (mouseEvent (c, position, mods));
    c.mouseUp (mouseEvent (c, position, mods));
}

void clickChip (ui::ModulationRow& row, int source)
{
    auto* chip = row.findChip (source);
    REQUIRE (chip != nullptr);
    clickAt (*chip, chip->getLocalBounds().getCentre().toFloat());
}

/** Chooses an item of "+ Modulación" (0: follower, 1: generator) as the user does. */
void chooseFromAddMenu (ui::SatPanel& page, int item)
{
    if (page.getAddSourceMenu() == nullptr)
        click (page.getModulationRow().getAddButton());
    auto* menu = page.getAddSourceMenu();
    REQUIRE (menu != nullptr);
    clickAt (*menu, menu->getItemBounds (item).getCentre().toFloat());
}
} // namespace

TEST_CASE ("Saturation modulation: the row sits under the band card, empty by default", "[ui][sat][mod][phase3]")
{
    SatUi ui;
    auto& page = *ui.page;
    auto& row = page.getModulationRow();
    CHECK (page.getDisplay().getHeight() == 162);
    CHECK (row.getHeight() == ui::SatPanel::modulationRowHeight);
    CHECK (page.getLocalBounds().contains (row.getBounds()));
    CHECK (row.getY() >= page.getKnob (SatField::low)->getBounds().getBottom());
    CHECK_FALSE (row.getBounds().intersects (page.getDisplay().getBounds()));

    // §12 (P.P., 2026-12-21): no modulation by default.
    CHECK (row.getNumChips() == 0);
    CHECK (row.getHint().startsWith ("Sin modulaciones"));
    CHECK (row.getAddButton().isEnabled());
    CHECK (row.getBounds().contains (row.getAddButton().getBounds() + row.getPosition()));
    CHECK (page.getSourceEditor() == nullptr);

    // The line the row replaced said how to use the display: its tooltip says it now.
    auto& display = page.getDisplay();
    const auto inBand = display.bandArea (0).getCentre().withY (120.0f);
    display.mouseMove (mouseEvent (display, inBand));
    const auto tip = display.getTooltip();
    CHECK (tip.startsWith ("Banda 1"));
    CHECK (tip.contains ("doble clic"));
    CHECK (tip.contains ("drive"));
}

TEST_CASE ("Saturation modulation: the add button offers the two kinds and adds the chosen one, up to 4 of each",
           "[ui][sat][mod][phase3]")
{
    SatUi ui;
    auto& page = *ui.page;
    auto& row = page.getModulationRow();
    auto& store = ui.processor.getSatModulation();

    click (row.getAddButton());
    auto* menu = page.getAddSourceMenu();
    REQUIRE (menu != nullptr);
    CHECK (menu->isAvailable (false));
    CHECK (menu->isAvailable (true));
    // Above the button, inside the page.
    const auto button = row.getAddButton().getBounds() + row.getPosition();
    CHECK (menu->getBottom() <= button.getY());
    CHECK (page.getLocalBounds().contains (menu->getBounds()));

    clickAt (*menu, menu->getItemBounds (0).getCentre().toFloat());
    CHECK (page.getAddSourceMenu() == nullptr);
    CHECK (store.get().followers[0].exists);
    CHECK (row.getNumChips() == 1);
    CHECK (row.getChipSource (0) == 0);
    // The new source's editor opens and its chip is outlined; the hint says how to connect it.
    REQUIRE (page.getSourceEditor() != nullptr);
    CHECK (page.getSourceEditor()->getSource() == 0);
    CHECK (row.getSelectedSource() == 0);
    CHECK (row.getHint().startsWith ("Arrastra el punto"));

    chooseFromAddMenu (page, 1);
    CHECK (store.get().generators[0].exists);
    CHECK (row.getNumChips() == 2);
    CHECK (page.getSourceEditor()->getSource() == sat::mod::generatorSource (0));

    // Escape or a click outside closes the menu without adding anything.
    click (row.getAddButton());
    REQUIRE (page.getAddSourceMenu() != nullptr);
    page.getAddSourceMenu()->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    CHECK (page.getAddSourceMenu() == nullptr);
    CHECK (row.getNumChips() == 2);

    for (int i = 0; i < 3; ++i)
        chooseFromAddMenu (page, 0);
    CHECK (row.getNumChips() == 5);

    // Followers are full: that item is greyed out and does nothing.
    click (row.getAddButton());
    menu = page.getAddSourceMenu();
    REQUIRE (menu != nullptr);
    CHECK_FALSE (menu->isAvailable (false));
    CHECK (menu->isAvailable (true));
    clickAt (*menu, menu->getItemBounds (0).getCentre().toFloat());
    CHECK (page.getAddSourceMenu() != nullptr);
    CHECK (row.getNumChips() == 5);
    page.closeAddSourceMenu();

    for (int i = 0; i < 3; ++i)
        chooseFromAddMenu (page, 1);
    CHECK (row.getNumChips() == 8);
    CHECK_FALSE (row.getAddButton().isEnabled());

    // Eight chips still fit: inside the row, apart, and clear of the button.
    for (int i = 0; i < row.getNumChips(); ++i)
    {
        const auto chip = row.getChip (i).getBounds();
        INFO ("chip " << i << " " << chip.toString());
        CHECK (row.getLocalBounds().contains (chip));
        CHECK (chip.getWidth() >= 60);
        CHECK_FALSE (chip.intersects (row.getAddButton().getBounds()));
        if (i > 0)
            CHECK (chip.getX() >= row.getChip (i - 1).getBounds().getRight());
    }
}

TEST_CASE ("Saturation modulation: a chip opens and closes its editor, over the display", "[ui][sat][mod][phase3]")
{
    SatUi ui;
    auto& page = *ui.page;
    auto& row = page.getModulationRow();
    page.addSource (false);
    page.addSource (true);
    page.closeSourceEditor();
    CHECK (row.getSelectedSource() == -1);

    clickChip (row, 0);
    auto* editor = page.getSourceEditor();
    REQUIRE (editor != nullptr);
    CHECK (editor->getSource() == 0);
    CHECK (row.getSelectedSource() == 0);
    CHECK (page.getLocalBounds().contains (editor->getBounds()));
    CHECK (page.getDisplay().getBounds().contains (editor->getBounds()));
    CHECK (editor->getWidth() == ui::SourceEditor::width);
    CHECK (editor->getHeight() == ui::SourceEditor::height);

    // Another chip: its editor replaces this one. The same chip again closes it.
    clickChip (row, sat::mod::generatorSource (0));
    REQUIRE (page.getSourceEditor() != nullptr);
    CHECK (page.getSourceEditor()->getSource() == sat::mod::generatorSource (0));
    clickChip (row, sat::mod::generatorSource (0));
    CHECK (page.getSourceEditor() == nullptr);
    CHECK (row.getSelectedSource() == -1);

    // × closes it too; the source keeps working.
    clickChip (row, 0);
    REQUIRE (page.getSourceEditor() != nullptr);
    click (page.getSourceEditor()->getCloseButton());
    CHECK (page.getSourceEditor() == nullptr);
    CHECK (ui.processor.getSatModulation().get().followers[0].exists);

    // The header's controls do not overlap and stay inside the card.
    clickChip (row, 0);
    editor = page.getSourceEditor();
    std::vector<juce::Component*> header { &editor->getInputDropdown(), &editor->getModeSelector(), &editor->getListenButton(),
                                           &editor->getCloseButton(), &editor->getGraph() };
    for (size_t i = 0; i < header.size(); ++i)
    {
        INFO (header[i]->getTitle() << " " << header[i]->getBounds().toString());
        CHECK (editor->getLocalBounds().contains (header[i]->getBounds()));
        for (size_t j = i + 1; j < header.size(); ++j)
            CHECK_FALSE (header[i]->getBounds().intersects (header[j]->getBounds()));
    }
}

TEST_CASE ("Saturation modulation: the follower's editor sets what it hears, its mode and its times",
           "[ui][sat][mod][phase3]")
{
    using namespace sat::mod;
    SatUi ui;
    auto& page = *ui.page;
    auto& store = ui.processor.getSatModulation();
    setParameter (ui.processor, param::id::satBands, 2.0f); // 3 bands
    page.refresh();
    const auto source = page.addSource (false);
    auto* editor = page.getSourceEditor();
    REQUIRE (editor != nullptr);

    // Entrada, Sidechain, Banda 1 … Banda 3.
    auto& input = editor->getInputDropdown();
    CHECK (input.getSelectedIndex() == inputMain);
    input.setSelectedIndex (bandInput (2), juce::sendNotificationSync);
    CHECK (store.get().followers[(size_t) source].input == bandInput (2));
    input.setSelectedIndex (inputSidechain, juce::sendNotificationSync);
    CHECK (store.get().followers[(size_t) source].input == inputSidechain);

    editor->getModeSelector().setSelectedIndex (1, juce::sendNotificationSync);
    CHECK (store.get().followers[(size_t) source].transient);
    editor->getModeSelector().setSelectedIndex (0, juce::sendNotificationSync);
    CHECK_FALSE (store.get().followers[(size_t) source].transient);

    auto* attack = editor->findKnob ("Attack");
    auto* release = editor->findKnob ("Release");
    REQUIRE (attack != nullptr);
    REQUIRE (release != nullptr);
    CHECK_FALSE (attack->isParameter()); // §12 answer 11: not automatable
    CHECK (attack->getValueText() == "10 ms");
    CHECK (release->getValueText() == "150 ms");
    const auto dial = juce::Point<float> ((float) attack->getWidth() * 0.5f, 20.0f);
    drag (*attack, dial, dial - juce::Point<float> (0.0f, 40.0f));
    CHECK (store.get().followers[(size_t) source].attackMs > 10.0f);
    drag (*release, dial, dial + juce::Point<float> (0.0f, 40.0f));
    CHECK (store.get().followers[(size_t) source].releaseMs < 150.0f);
    attack->resetToDefault();
    CHECK (store.get().followers[(size_t) source].attackMs == Catch::Approx (10.0f));

    // Changes made elsewhere (a preset, the host) show on the next refresh.
    store.edit ([source] (Settings& m)
    {
        m.followers[(size_t) source].attackMs = 2.5f;
        m.followers[(size_t) source].transient = true;
        m.followers[(size_t) source].input = bandInput (0);
    });
    page.refresh();
    CHECK (attack->getValueText() == "2,5 ms");
    CHECK (editor->getModeSelector().getSelectedIndex() == 1);
    CHECK (editor->getInputDropdown().getSelectedIndex() == bandInput (0));

    // The chip's second line says what it hears and how.
    CHECK (ui::modview::summary (store.get(), source) == juce::String (juce::CharPointer_UTF8 ("Banda 1 \xc2\xb7 transitorio")));
}

TEST_CASE ("Saturation modulation: the generator's editor, its values and the envelope's handles", "[ui][sat][mod][phase3]")
{
    using namespace sat::mod;
    using H = ui::SourceEditor;
    SatUi ui;
    auto& page = *ui.page;
    auto& store = ui.processor.getSatModulation();
    const auto source = page.addSource (true);
    REQUIRE (source == generatorSource (0));
    auto* editor = page.getSourceEditor();
    REQUIRE (editor != nullptr);
    const auto gen = [&] { return store.get().generators[0]; };

    editor->getModeSelector().setSelectedIndex (1, juce::sendNotificationSync);
    CHECK (gen().neutralSustain);

    for (const auto* name : { "Threshold", "Delay", "Attack", "Decay", "Sustain", "Hold", "Release" })
    {
        INFO (name);
        auto* knob = editor->findKnob (name);
        REQUIRE (knob != nullptr);
        CHECK (editor->getLocalBounds().contains (knob->getBounds()));
        CHECK_FALSE (knob->getBounds().intersects (editor->getGraph().getBounds()));
    }
    CHECK (editor->findKnob ("Threshold")->getValueText() == juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "24,0 dB")));
    CHECK (editor->findKnob ("Sustain")->getValueText() == "45 %");
    CHECK (editor->findKnob ("Decay")->getValueText() == "120 ms");

    // Values drag up and down, like the band's mini panel.
    auto& hold = *editor->findKnob ("Hold");
    drag (hold, { 10.0f, 9.0f }, { 10.0f, -31.0f });
    CHECK (gen().holdMs > 50.0f);
    auto& threshold = *editor->findKnob ("Threshold");
    const auto dial = juce::Point<float> ((float) threshold.getWidth() * 0.5f, 20.0f);
    drag (threshold, dial, dial - juce::Point<float> (0.0f, 30.0f));
    CHECK (gen().thresholdDb > -24.0f);

    auto& graph = editor->getGraph();
    const auto handle = [&] (H::GeneratorHandle h) { return editor->getHandlePosition (h); };
    const auto dragHandle = [&] (H::GeneratorHandle h, juce::Point<float> by) { drag (graph, handle (h), handle (h) + by); };

    // Sideways: times. The end of the attack moves right, so the attack is longer, and so on.
    const auto before = gen();
    dragHandle (H::attackEnd, { 20.0f, 0.0f });
    CHECK (gen().attackMs > before.attackMs);
    CHECK (gen().sustain == before.sustain);
    dragHandle (H::releaseEnd, { -20.0f, 0.0f });
    CHECK (gen().releaseMs < before.releaseMs);
    dragHandle (H::delayEnd, { 15.0f, 0.0f });
    CHECK (gen().delayMs > 0.0f);

    // Up and down: sustain.
    dragHandle (H::releaseStart, { 0.0f, -20.0f });
    CHECK (gen().sustain > before.sustain);
    const auto sustainNow = gen().sustain;
    dragHandle (H::decayEnd, { 0.0f, 30.0f });
    CHECK (gen().sustain < sustainNow);

    // Middle dots bend the curve: up makes the attack start fast (negative slope), the decay slow.
    dragHandle (H::attackSlope, { 0.0f, -20.0f });
    CHECK (gen().attackSlope < 0.0f);
    dragHandle (H::decaySlope, { 0.0f, -20.0f });
    CHECK (gen().decaySlope > 0.0f);
    dragHandle (H::releaseSlope, { 0.0f, 20.0f });
    CHECK (gen().releaseSlope < 0.0f);
    // A double click makes it straight again.
    graph.mouseDoubleClick (mouseEvent (graph, handle (H::attackSlope)));
    CHECK (gen().attackSlope == 0.0f);

    // Dragging never goes out of range.
    dragHandle (H::releaseEnd, { 3000.0f, 0.0f });
    CHECK (gen().releaseMs == Catch::Approx (maxGeneratorReleaseMs));
    dragHandle (H::releaseStart, { 0.0f, -3000.0f });
    CHECK (gen().sustain == 1.0f);
    CHECK (gen().exists);
    CHECK (gen().input == inputMain);
}

TEST_CASE ("Saturation modulation: listening hears the source, and never stays on behind the user's back",
           "[ui][sat][mod][phase3]")
{
    SatUi ui;
    auto& page = *ui.page;
    auto& p = ui.processor;
    const auto follower = page.addSource (false);
    auto* editor = page.getSourceEditor();
    REQUIRE (editor != nullptr);

    auto& listen = editor->getListenButton();
    listen.press (0.0);
    listen.release (0.1); // a click: stays on
    CHECK (p.getSaturationListenSource() == follower);
    listen.press (1.0);
    listen.release (1.1);
    CHECK (p.getSaturationListenSource() == -1);
    listen.press (2.0); // held: only while pressed
    CHECK (p.getSaturationListenSource() == follower);
    listen.release (3.0);
    CHECK (p.getSaturationListenSource() == -1);

    // Closing the editor stops it.
    listen.press (4.0);
    listen.release (4.1);
    page.closeSourceEditor();
    CHECK (p.getSaturationListenSource() == -1);

    // Another editor shows it off; closing the window stops it too, and it is never saved.
    const auto generator = page.addSource (true);
    page.getSourceEditor()->getListenButton().press (5.0);
    page.getSourceEditor()->getListenButton().release (5.1);
    CHECK (p.getSaturationListenSource() == generator);
    page.refresh();
    CHECK (page.getSourceEditor()->getListenButton().isOn());
    juce::MemoryBlock state;
    p.getStateInformation (state);
    PMelodiesProcessor other;
    other.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (other.getSaturationListenSource() == -1);
    p.editorBeingDeleted (ui.editor.get());
    ui.editor.reset();
    CHECK (p.getSaturationListenSource() == -1);
}

TEST_CASE ("Saturation modulation: removing a source takes its chip, its editor and its connections",
           "[ui][sat][mod][phase3]")
{
    using namespace sat::mod;
    SatUi ui;
    auto& page = *ui.page;
    auto& row = page.getModulationRow();
    auto& store = ui.processor.getSatModulation();
    const auto follower = page.addSource (false);
    page.addSource (true);
    store.edit ([follower] (Settings& m) { m.connect (follower, Target::forBand (0, BandTarget::drive)); });
    clickChip (row, follower);
    REQUIRE (page.getSourceEditor() != nullptr);
    page.getSourceEditor()->getListenButton().press (0.0);
    page.getSourceEditor()->getListenButton().release (0.1);
    REQUIRE (ui.processor.getSaturationListenSource() == follower);

    row.removeSource (follower); // the chip's right-click menu
    page.refresh();
    CHECK_FALSE (store.get().sourceExists (follower));
    CHECK (store.get().findSlot (follower, Target::forBand (0, BandTarget::drive)) < 0);
    CHECK (row.getNumChips() == 1);
    CHECK (row.findChip (follower) == nullptr);
    CHECK (page.getSourceEditor() == nullptr);
    CHECK (ui.processor.getSaturationListenSource() == -1);

    // Removed elsewhere (a preset loaded): the row follows.
    store.edit ([] (Settings& m) { m = Settings {}; });
    page.refresh();
    CHECK (row.getNumChips() == 0);
    CHECK (row.getHint().startsWith ("Sin modulaciones"));
}

TEST_CASE ("Saturation modulation: every control of the row, the menu and the editors has a help tooltip",
           "[ui][sat][mod][tooltips][phase3]")
{
    SatUi ui;
    auto& page = *ui.page;
    page.addSource (false);
    page.addSource (true);
    page.closeSourceEditor();

    int checked = 0;
    const auto checkAll = [&]
    {
        forEachChild (page, [&] (juce::Component& c)
        {
            const auto interactive = dynamic_cast<juce::Button*> (&c) != nullptr || dynamic_cast<ui::Knob*> (&c) != nullptr
                                     || dynamic_cast<ui::SegmentedSelector*> (&c) != nullptr
                                     || dynamic_cast<ui::Dropdown*> (&c) != nullptr;
            if (! interactive || c.findParentComponentOfClass<ui::Dropdown>() != nullptr)
                return;
            auto* client = dynamic_cast<juce::TooltipClient*> (&c);
            INFO (c.getTitle());
            REQUIRE (client != nullptr);
            CHECK (client->getTooltip().isNotEmpty());
            ++checked;
        });
        // The chips are not buttons, but they say what they do.
        auto& row = page.getModulationRow();
        for (int i = 0; i < row.getNumChips(); ++i)
        {
            auto* client = dynamic_cast<juce::TooltipClient*> (&row.getChip (i));
            REQUIRE (client != nullptr);
            CHECK (client->getTooltip().contains ("Clic derecho"));
        }
    };

    page.openSourceEditor (0);
    checkAll();
    page.openSourceEditor (sat::mod::generatorSource (0));
    checkAll();
    CHECK (checked > 40);
}

//==============================================================================
// Modulation, part 2: connecting, the connections of a knob, rings and the display.

namespace
{
/** Settings of the saturation's modulation now. */
const sat::mod::Settings& modulation (SatUi& ui) { return ui.processor.getSatModulation().get(); }

juce::Point<float> dialOf (ui::SatPanel& page, SatField field)
{
    auto* knob = page.getKnob (field);
    return knob->getDialCentre() + knob->getPosition().toFloat();
}

/** Hits and quiet, so followers and generators move. */
juce::AudioBuffer<float> hits (int samples)
{
    auto buffer = makeNoise (2, samples, 0.02f);
    for (int i = 0; i < samples; i += 4800)
        for (int k = 0; k < 1200 && i + k < samples; ++k)
            for (int ch = 0; ch < 2; ++ch)
                buffer.setSample (ch, i + k, buffer.getSample (ch, i + k) * 30.0f);
    return buffer;
}

std::vector<juce::String> menuTexts (const juce::PopupMenu& menu)
{
    std::vector<juce::String> texts;
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        texts.push_back (it.getItem().text);
    return texts;
}

bool menuItemTicked (const juce::PopupMenu& menu, int id)
{
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        if (it.getItem().itemID == id)
            return it.getItem().isTicked;
    return false;
}
} // namespace

TEST_CASE ("Saturation modulation: dragging a chip to a knob connects it and shows its connections", "[ui][sat][mod][phase3]")
{
    using namespace sat::mod;
    SatUi ui;
    auto& page = *ui.page;
    auto& row = page.getModulationRow();
    setParameter (ui.processor, param::id::satBands, 2.0f); // 3 bands
    ui.controller().setSelectedBand (1);
    page.refresh();
    const auto source = page.addSource (false);
    page.closeSourceEditor();

    // Every band knob of the shown band, every crossover and every band column can take it.
    const auto targets = page.getConnectTargets();
    CHECK (targets.size() == 10 + 2 + 3);
    for (const auto field : { SatField::drive, SatField::mix, SatField::level, SatField::low, SatField::presence })
    {
        const auto t = page.connectTargetAt (dialOf (page, field) + juce::Point<float> (6.0f, 8.0f)); // near is enough
        REQUIRE (t.has_value());
        CHECK (t->target == Target::forBand (1, *ui::modtarget::bandTargetOf (field)));
    }
    const auto crossoverButton = page.getDisplay().slopeButton (1).getCentre() + page.getDisplay().getPosition().toFloat();
    REQUIRE (page.connectTargetAt (crossoverButton).has_value());
    CHECK (page.connectTargetAt (crossoverButton)->target == Target::forCrossover (1));
    const auto inBand0 = page.getDisplay().bandArea (0).getCentre() + page.getDisplay().getPosition().toFloat();
    REQUIRE (page.connectTargetAt (inBand0).has_value());
    CHECK (page.connectTargetAt (inBand0)->target == Target::forBand (0, BandTarget::drive));
    CHECK_FALSE (page.connectTargetAt ({ 4.0f, 4.0f }).has_value());

    // A real drag from the chip's dot to Mix.
    auto& chip = *row.findChip (source);
    const auto chipInPage = (chip.getPosition() + row.getPosition()).toFloat();
    const auto from = juce::Point<float> (14.0f, (float) chip.getHeight() * 0.5f);
    const auto to = dialOf (page, SatField::mix) - chipInPage;
    chip.mouseDown (mouseEvent (chip, from));
    chip.mouseDrag (mouseEvent (chip, from + juce::Point<float> (10.0f, -10.0f)));
    CHECK (page.isConnecting());
    chip.mouseDrag (mouseEvent (chip, to));
    chip.mouseUp (mouseEvent (chip, to));
    CHECK_FALSE (page.isConnecting());
    const auto slot = modulation (ui).findSlot (source, Target::forBand (1, BandTarget::mix));
    REQUIRE (slot >= 0);
    CHECK (modulation (ui).slots[(size_t) slot].amount == 0.5f); // default amount (internal decision)
    CHECK (page.getSourceEditor() == nullptr);                    // a drag is not a click on the chip
    // Its connections open, next to the knob, inside the page.
    REQUIRE (page.getSlotPanel() != nullptr);
    CHECK (page.getSlotPanel()->getTarget() == Target::forBand (1, BandTarget::mix));
    CHECK (page.getLocalBounds().contains (page.getSlotPanel()->getBounds()));
    CHECK_FALSE (page.getSlotPanel()->getBounds().intersects (page.anchorOf (Target::forBand (1, BandTarget::mix))));
    page.closeSlotPanel();

    // Dropped nowhere: nothing changes. Dropped on a crossover or a band column: connected there.
    page.beginConnect (source);
    CHECK_FALSE (page.endConnect ({ 4.0f, 4.0f }));
    page.beginConnect (source);
    CHECK (page.endConnect (crossoverButton));
    CHECK (modulation (ui).findSlot (source, Target::forCrossover (1)) >= 0);
    page.beginConnect (source);
    CHECK (page.endConnect (inBand0));
    CHECK (modulation (ui).findSlot (source, Target::forBand (0, BandTarget::drive)) >= 0);

    // The open editor hides during the drag (it covers the display) and comes back.
    page.openSourceEditor (source);
    page.beginConnect (source);
    CHECK_FALSE (page.getSourceEditor()->isVisible());
    page.endConnect ({ 4.0f, 4.0f });
    CHECK (page.getSourceEditor()->isVisible());
}

TEST_CASE ("Saturation modulation: right click on a knob or a crossover connects, adds and removes", "[ui][sat][mod][phase3]")
{
    using namespace sat::mod;
    namespace mt = ui::modtarget;
    SatUi ui;
    auto& page = *ui.page;
    setParameter (ui.processor, param::id::satBands, 1.0f); // 2 bands
    page.refresh();
    const auto follower = page.addSource (false);
    page.closeSourceEditor();
    const auto drive = Target::forBand (0, BandTarget::drive);

    // The knob has a right click (it does not move the knob).
    auto* knob = page.getKnob (SatField::drive);
    REQUIRE (knob->onPopupMenu != nullptr);
    auto knobAsked = false;
    knob->onPopupMenu = [&] (const juce::MouseEvent&) { knobAsked = true; }; // the real menu needs a screen
    const auto before = ui.band (0, SatField::drive);
    juce::ModifierKeys right (juce::ModifierKeys::rightButtonModifier);
    knob->mouseDown (mouseEvent (*knob, knob->getDialCentre(), right));
    knob->mouseDrag (mouseEvent (*knob, knob->getDialCentre() - juce::Point<float> (0.0f, 30.0f), right));
    knob->mouseUp (mouseEvent (*knob, knob->getDialCentre() - juce::Point<float> (0.0f, 30.0f), right));
    CHECK (ui.band (0, SatField::drive) == before);
    CHECK (knobAsked);

    auto menu = page.buildTargetMenu (drive);
    const auto texts = menuTexts (menu);
    CHECK (texts.front() == "MODULAR DRIVE CON");
    CHECK (std::find (texts.begin(), texts.end(), "Seguidor 1") != texts.end());
    CHECK (std::find (texts.begin(), texts.end(), "Nuevo seguidor") != texts.end());
    CHECK (std::find (texts.begin(), texts.end(), "Nuevo generador") != texts.end());
    CHECK_FALSE (menuItemTicked (menu, mt::menuSourceBase + follower));

    // A source: connect; again: disconnect.
    page.handleTargetMenuResult (drive, mt::menuSourceBase + follower);
    CHECK (modulation (ui).findSlot (follower, drive) >= 0);
    CHECK (menuItemTicked (page.buildTargetMenu (drive), mt::menuSourceBase + follower));
    page.handleTargetMenuResult (drive, mt::menuSourceBase + follower);
    CHECK (modulation (ui).findSlot (follower, drive) < 0);

    // New generator: added and connected at once.
    page.handleTargetMenuResult (drive, mt::menuNewGenerator);
    CHECK (modulation (ui).generators[0].exists);
    CHECK (modulation (ui).findSlot (generatorSource (0), drive) >= 0);
    page.handleTargetMenuResult (drive, mt::menuSourceBase + follower);
    const auto removeAll = menuTexts (page.buildTargetMenu (drive)).back();
    CHECK (removeAll == "Quitar modulaciones (2)");
    page.handleTargetMenuResult (drive, mt::menuRemoveAll);
    CHECK (mt::slotsReaching (modulation (ui), drive).empty());
    CHECK (modulation (ui).sourceExists (follower)); // the sources stay

    // A crossover: a right click on its line asks for its menu and does not move it.
    auto& display = page.getDisplay();
    int asked = -1;
    display.onCrossoverPopupMenu = [&] (int crossover) { asked = crossover; };
    const auto hz = ui.value (param::satCrossoverId (1));
    const auto line = juce::Point<float> (display.xForFrequency (hz), 30.0f);
    display.mouseDown (mouseEvent (display, line, right));
    display.mouseDrag (mouseEvent (display, line + juce::Point<float> (40.0f, 0.0f), right));
    display.mouseUp (mouseEvent (display, line + juce::Point<float> (40.0f, 0.0f), right));
    CHECK (asked == 0);
    CHECK (ui.value (param::satCrossoverId (1)) == Catch::Approx (hz));
    CHECK (menuTexts (page.buildTargetMenu (Target::forCrossover (0))).front() == "MODULAR CROSSOVER 1 CON");

    // Full: no more followers to add from here.
    for (int i = 0; i < 3; ++i)
        page.handleTargetMenuResult (drive, mt::menuNewFollower);
    for (juce::PopupMenu::MenuItemIterator it (page.buildTargetMenu (drive)); it.next();)
        if (it.getItem().itemID == mt::menuNewFollower)
            CHECK_FALSE (it.getItem().isEnabled);
}

TEST_CASE ("Saturation modulation: the connections of a knob: sign, amount, on/off, remove and the amount's modulation",
           "[ui][sat][mod][phase3]")
{
    using namespace sat::mod;
    SatUi ui;
    auto& page = *ui.page;
    auto& store = ui.processor.getSatModulation();
    const auto a = page.addSource (false);
    const auto b = page.addSource (false);
    page.closeSourceEditor();
    const auto drive = Target::forBand (0, BandTarget::drive);
    auto slot = -1;
    store.edit ([&] (Settings& m) { slot = m.connect (a, drive); });
    page.refresh();

    // The knob shows a follower's dot; a click on it opens the connections.
    auto* knob = page.getKnob (SatField::drive);
    REQUIRE (knob->getModulation().connected);
    clickAt (*knob, knob->getModulationDotsArea().getCentre());
    auto* panel = page.getSlotPanel();
    REQUIRE (panel != nullptr);
    CHECK (panel->getTarget() == drive);
    REQUIRE (panel->getNumRows() == 1);
    auto row = panel->getRow (0);
    CHECK (row.slot == slot);
    CHECK_FALSE (row.meta);

    click (*row.sign);
    CHECK (store.get().slots[(size_t) slot].inverted);
    click (*row.sign);
    CHECK_FALSE (store.get().slots[(size_t) slot].inverted);

    auto& bar = *row.amount;
    drag (bar, { 10.0f, 8.0f }, { (float) bar.getWidth() - 4.0f - 0.2f * ((float) bar.getWidth() - 8.0f), 8.0f });
    CHECK (store.get().slots[(size_t) slot].amount == Catch::Approx (0.8f).margin (0.02f));
    bar.mouseDoubleClick (mouseEvent (bar, { 10.0f, 8.0f }));
    CHECK (store.get().slots[(size_t) slot].amount == Catch::Approx (0.5f));

    click (*row.power);
    CHECK_FALSE (store.get().slots[(size_t) slot].enabled);
    CHECK_FALSE (store.get().isSlotActive (slot));
    click (*row.power);
    CHECK (store.get().slots[(size_t) slot].enabled);

    // ⋯: Seguidor 2 modulates the amount of Seguidor 1 (one level, §12 answer 5).
    const auto metaId = 1000 + 16 * slot + b;
    {
        auto more = panel->buildMoreMenu();
        bool found = false;
        for (juce::PopupMenu::MenuItemIterator it (more, true); it.next();)
            found = found || it.getItem().itemID == metaId;
        CHECK (found);
    }
    panel->handleMoreMenuResult (metaId);
    const auto meta = store.get().findSlot (b, Target::forSlot (slot));
    REQUIRE (meta >= 0);
    page.refresh();
    panel = page.getSlotPanel();
    REQUIRE (panel->getNumRows() == 2);
    CHECK (panel->getRow (1).meta);
    CHECK (panel->getRow (1).slot == meta);
    CHECK (panel->getFooter() == "Seguidor 2 modula la cantidad de Seguidor 1");
    // A meta row offers no further level.
    {
        auto more = panel->buildMoreMenu();
        for (juce::PopupMenu::MenuItemIterator it (more, true); it.next();)
            CHECK (it.getItem().itemID < 1000 + 16 * meta);
    }

    // × on the first row removes it and the one that modulated it; the panel goes when nothing is left.
    click (*panel->getRow (0).remove);
    CHECK_FALSE (store.get().slots[(size_t) slot].exists);
    CHECK_FALSE (store.get().slots[(size_t) meta].exists);
    page.refresh();
    CHECK (page.getSlotPanel() == nullptr);
    CHECK_FALSE (knob->getModulation().connected);

    // Every control of the panel has a help tooltip.
    store.edit ([&] (Settings& m) { m.connect (a, drive); });
    page.refresh();
    page.openSlotPanel (drive);
    panel = page.getSlotPanel();
    REQUIRE (panel != nullptr);
    row = panel->getRow (0);
    for (juce::Component* c : { (juce::Component*) row.sign, row.amount, (juce::Component*) row.power, (juce::Component*) row.remove,
                                (juce::Component*) &panel->getMoreButton() })
    {
        auto* client = dynamic_cast<juce::TooltipClient*> (c);
        INFO (c->getTitle());
        REQUIRE (client != nullptr);
        CHECK (client->getTooltip().isNotEmpty());
    }
}

TEST_CASE ("Saturation modulation: modulated knobs show a ring and dots; the display shows crossovers and levels moving",
           "[ui][sat][mod][phase3]")
{
    using namespace sat::mod;
    SatUi ui;
    auto& page = *ui.page;
    auto& store = ui.processor.getSatModulation();
    setParameter (ui.processor, param::id::satBands, 1.0f); // 2 bands
    page.refresh();
    const auto follower = page.addSource (false);
    const auto generator = page.addSource (true);
    page.closeSourceEditor();
    const auto& theme = ui::themeOf (page);

    store.edit ([&] (Settings& m)
    {
        m.connect (follower, Target::forBand (0, BandTarget::drive));
        m.connect (generator, Target::forBand (0, BandTarget::drive));
        m.slots[(size_t) m.connect (generator, Target::forBand (0, BandTarget::level))].inverted = true;
        m.connect (follower, Target::forCrossover (0));
    });
    page.refresh();

    auto* drive = page.getKnob (SatField::drive);
    CHECK (drive->getModulation().connected);
    CHECK (drive->getModulation().numDots == 2);
    CHECK (drive->getModulation().dots[0] == theme.colours.modFollower);
    CHECK (drive->getModulation().dots[1] == theme.colours.modGenerator);
    CHECK (drive->getModulation().ring == theme.colours.modFollower);
    CHECK_FALSE (page.getKnob (SatField::mix)->getModulation().connected);
    // The dots stay inside the knob.
    CHECK (drive->getLocalBounds().toFloat().contains (drive->getModulationDotsArea()));

    // The audio runs: the knob's ring and the display show where the modulation takes them.
    runProcessor (ui.processor, hits (48000), blockSizes (48000 - 2400, 512));
    page.refresh();
    const auto now = drive->getModulation().now;
    CHECK (now >= 0.0f);
    CHECK (now <= 1.0f);

    const auto& view = page.getDisplay().getModulation();
    REQUIRE (view.crossoverConnected[0]);
    CHECK_FALSE (view.crossoverConnected[1]);
    const auto hz = ui.value (param::satCrossoverId (1));
    CHECK (view.crossoverLowHz[0] == Catch::Approx (hz).epsilon (0.001));      // a follower only adds
    CHECK (view.crossoverHighHz[0] > hz * 2.0);                               // 50 % of 10 octaves
    CHECK (view.crossoverNowHz[0] >= view.crossoverLowHz[0] * 0.999);
    CHECK (view.crossoverNowHz[0] <= view.crossoverHighHz[0] * 1.001);
    REQUIRE (view.levelConnected[0]);
    CHECK_FALSE (view.levelConnected[1]);
    CHECK (view.levelNowDb[0] <= ui.band (0, SatField::level) + 0.01f); // inverted: it can only go down
    CHECK (view.levelColour[0] == theme.colours.modGenerator);

    // The knobs follow the shown band.
    ui.controller().setSelectedBand (1);
    page.refresh();
    CHECK_FALSE (page.getKnob (SatField::drive)->getModulation().connected);
    ui.controller().setSelectedBand (0);
    page.refresh();
    CHECK (page.getKnob (SatField::drive)->getModulation().connected);

    // Saturation knobs make room for their dots; the knobs of the other pages do not change.
    CHECK (page.getKnob (SatField::drive)->getPreferredBounds().getWidth() >= 60);
    ui::Knob plain (*ui.processor.getState().getParameter (param::id::mix), "Mix");
    CHECK (plain.getPreferredBounds().getWidth() == 60);
}
