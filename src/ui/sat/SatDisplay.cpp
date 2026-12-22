// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/sat/SatDisplay.h"

#include "PluginProcessor.h"
#include "core/ValueFormat.h"
#include "ui/Icons.h"
#include "ui/sat/SatBandPopup.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
using param::SatField;

juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

constexpr double lowestHz = 20.0, highestHz = 20000.0;
constexpr float levelTop = 68.0f;       // +24 dB, below the mini panel
constexpr float levelBottomGap = 28.0f; // −24 dB, above the crossover frequencies
constexpr float labelHeight = 14.0f;
constexpr float labelBottomGap = 6.0f;
constexpr float slopeButtonWidth = 26.0f;
constexpr float slopeButtonHeight = 18.0f;
constexpr float handleRadius = 5.0f;
constexpr float crossoverHit = 5.0f;
constexpr int spectrumStep = 3;
constexpr double analyserTopDb = 6.0, analyserBottomDb = -84.0;
constexpr std::array<double, 6> gridHz { 50.0, 100.0, 500.0, 1000.0, 5000.0, 10000.0 };

juce::String driveText (float db) { return "Drive " + format::number (db, 1) + " dB"; }

juce::String slopeText (int slopeIndex)
{
    return juce::String (dsp::sat::crossoverSlopes[(size_t) juce::jlimit (0, (int) dsp::sat::crossoverSlopes.size() - 1, slopeIndex)])
           + " dB/oct";
}

/** Two slopes crossing, steeper with the slope index (inspired by the crossover buttons of Saturn 2). */
void drawSlopeIcon (juce::Graphics& g, juce::Rectangle<float> area, int slopeIndex, juce::Colour colour)
{
    static constexpr std::array<float, 4> spread { 0.95f, 0.62f, 0.38f, 0.18f };
    const auto d = area.getWidth() * 0.5f * spread[(size_t) juce::jlimit (0, 3, slopeIndex)];
    const auto cx = area.getCentreX();
    juce::Path p;
    p.startNewSubPath (area.getX(), area.getY());
    p.lineTo (cx - d, area.getY());
    p.lineTo (cx + d, area.getBottom());
    p.startNewSubPath (area.getRight(), area.getY());
    p.lineTo (cx + d, area.getY());
    p.lineTo (cx - d, area.getBottom());
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace

SatDisplay::SatDisplay (SatController& c) : controller (c), popup (std::make_unique<SatBandPopup> (*this, c))
{
    setTitle (text ("Bandas de la saturaci\xc3\xb3n"));
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (true);

    addChildComponent (*popup);
    popup->onHoverChanged = [this] (bool isOver, juce::Point<float> position)
    {
        if (! isOver)
            // Back on the display (or out of it): the band under the pointer there.
            hoveredBand = getLocalBounds().toFloat().contains (position) ? bandAt (position) : -1;
        updatePopup();
        repaint();
    };
    popup->onBandsChanged = [this] (bool bandRemoved)
    {
        if (bandRemoved)
            hoveredBand = -1; // the bands moved under the pointer: back to the selected one until it moves
        updatePopup();
        repaint();
    };
    popup->onStyleClicked = [this] (juce::Rectangle<int> anchor)
    {
        if (onStyleMenuRequested)
            onStyleMenuRequested (anchor);
    };
}

SatDisplay::~SatDisplay() = default;

//==============================================================================
float SatDisplay::xForFrequency (double hz) const noexcept
{
    return (float) (getWidth() * std::log (juce::jlimit (lowestHz, highestHz, hz) / lowestHz) / std::log (highestHz / lowestHz));
}

double SatDisplay::frequencyForX (float x) const noexcept
{
    return lowestHz * std::pow (highestHz / lowestHz, juce::jlimit (0.0, 1.0, (double) x / juce::jmax (1, getWidth())));
}

juce::Rectangle<float> SatDisplay::bandArea (int band) const
{
    const auto count = controller.getNumBands();
    const auto left = band <= 0 ? 0.0f : xForFrequency (controller.lowerEdge (band));
    const auto right = band >= count - 1 ? (float) getWidth() : xForFrequency (controller.upperEdge (band));
    return { left, 0.0f, juce::jmax (0.0f, right - left), (float) getHeight() };
}

int SatDisplay::bandAt (juce::Point<float> position) const
{
    for (int b = 0; b < controller.getNumBands(); ++b)
        if (const auto area = bandArea (b); position.x >= area.getX() && position.x < area.getRight())
            return b;
    return controller.getNumBands() - 1;
}

juce::Rectangle<float> SatDisplay::crossoverLabel (int crossover) const
{
    const auto hz = controller.getCrossovers()[(size_t) crossover];
    const auto x = xForFrequency (hz);
    const auto width = std::ceil (textWidth (themeOf (*this).mono (10.0f), format::frequency (hz))) + 4.0f;
    // Right of the line, or left of it near the right edge.
    const auto left = x + 4.0f + width <= (float) getWidth() - 4.0f ? x + 4.0f : x - 4.0f - width;
    return { left, (float) getHeight() - labelBottomGap - labelHeight, width, labelHeight };
}

juce::Rectangle<float> SatDisplay::slopeButton (int crossover) const
{
    const auto x = xForFrequency (controller.getCrossovers()[(size_t) crossover]);
    return juce::Rectangle<float> (slopeButtonWidth, slopeButtonHeight).withCentre ({ x, yForLevel (0.0f) });
}

int SatDisplay::slopeButtonAt (juce::Point<float> position) const
{
    for (int j = 0; j < controller.getNumBands() - 1; ++j)
        if (slopeButton (j).expanded (2.0f).contains (position))
            return j;
    return -1;
}

int SatDisplay::crossoverAt (juce::Point<float> position) const
{
    // Frequencies first (they are wider than the lines), the nearest line otherwise.
    for (int j = 0; j < controller.getNumBands() - 1; ++j)
        if (crossoverLabel (j).expanded (2.0f).contains (position))
            return j;

    auto best = -1;
    auto bestDistance = crossoverHit;
    for (int j = 0; j < controller.getNumBands() - 1; ++j)
    {
        const auto distance = std::abs (position.x - xForFrequency (controller.getCrossovers()[(size_t) j]));
        if (distance <= bestDistance)
        {
            bestDistance = distance;
            best = j;
        }
    }
    return best;
}

float SatDisplay::yForLevel (float db) const noexcept
{
    const auto bottom = (float) getHeight() - levelBottomGap;
    return juce::jmap (juce::jlimit (-sat::maxLevelDb, sat::maxLevelDb, db), -sat::maxLevelDb, sat::maxLevelDb, bottom, levelTop);
}

float SatDisplay::levelForY (float y) const noexcept
{
    const auto bottom = (float) getHeight() - levelBottomGap;
    return juce::jlimit (-sat::maxLevelDb, sat::maxLevelDb, juce::jmap (y, bottom, levelTop, -sat::maxLevelDb, sat::maxLevelDb));
}

juce::Point<float> SatDisplay::levelHandle (int band) const
{
    return { bandArea (band).getCentreX(), yForLevel (controller.getBand (band).levelDb) };
}

float SatDisplay::driveFillHeight (float driveDb) const noexcept
{
    // Square root: the first dB of drive are already visible.
    return std::sqrt (juce::jlimit (0.0f, 1.0f, driveDb / sat::maxDriveDb)) * ((float) getHeight() - 12.0f);
}

//==============================================================================
void SatDisplay::refresh()
{
    auto& tap = controller.getProcessor().getEngine().getSaturationAnalyzer();
    if (! juce::exactlyEqual (analyser.getSampleRate(), tap.getSampleRate()) && tap.getSampleRate() > 0.0)
        analyser.prepare (tap.getSampleRate());
    auto changed = analyser.update (tap);

    // Everything the display shows, so changes from the host repaint it too.
    juce::String state;
    state << controller.getNumBands() << '/' << controller.getSelectedBand() << '/' << (int) controller.getSoloMask();
    for (const auto hz : controller.getCrossovers())
        state << '/' << hz;
    for (int j = 0; j < controller.getNumBands() - 1; ++j)
        state << '/' << controller.getSlopeIndex (j);
    for (int b = 0; b < controller.getNumBands(); ++b)
    {
        const auto band = controller.getBand (b);
        state << '/' << (int) band.style << ':' << band.driveDb << ':' << band.levelDb << ':' << (int) band.bypassed;
    }
    if (state != shownState)
    {
        shownState = state;
        changed = true;
    }

    if (changed)
        repaint();

    // Follows automation and changes made elsewhere.
    updatePopup();
}

int SatDisplay::popupBand() const
{
    const auto count = controller.getNumBands();
    const auto valid = [count] (int b) { return b >= 0 && b < count; };
    if (popup->isTyping() && valid (popup->getBand()))
        return popup->getBand();
    if ((drag == Drag::drive || drag == Drag::level) && valid (dragTarget))
        return dragTarget;
    if (popup->isHovered() && popup->isVisible() && valid (popup->getBand()))
        return popup->getBand();
    if (valid (hoveredBand))
        return hoveredBand;
    return controller.getSelectedBand();
}

void SatDisplay::updatePopup()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;
    const auto band = popupBand();
    popup->update (band, bandArea (band), getLocalBounds());
}

//==============================================================================
void SatDisplay::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto copper = theme.moduleColour (ModuleId::saturation);
    const auto bounds = getLocalBounds().toFloat();
    const auto height = bounds.getHeight();

    g.setColour (c.window);
    g.fillRoundedRectangle (bounds, 8.0f);

    {
        juce::Graphics::ScopedSaveState clip (g);
        juce::Path outline;
        outline.addRoundedRectangle (bounds, 8.0f);
        g.reduceClipRegion (outline);

        g.setColour (c.grid);
        for (const auto hz : gridHz)
            g.drawVerticalLine (juce::roundToInt (xForFrequency (hz)), 0.0f, height);

        // Output spectrum, faint.
        if (analyser.getSampleRate() > 0.0)
        {
            juce::Path spectrum;
            const auto toY = [&] (float db)
            { return (float) juce::jmap ((double) db, analyserBottomDb, analyserTopDb, (double) height, 0.0); };
            spectrum.startNewSubPath (0.0f, height);
            for (int x = 0; x <= getWidth(); x += spectrumStep)
                spectrum.lineTo ((float) x, juce::jlimit (0.0f, height, toY (analyser.levelAt (frequencyForX ((float) x)))));
            spectrum.lineTo (bounds.getRight(), height);
            spectrum.closeSubPath();
            g.setColour (c.text.withAlpha (0.06f));
            g.fillPath (spectrum);
        }

        const auto count = controller.getNumBands();
        const auto selected = controller.getSelectedBand();
        const auto soloActive = (controller.getSoloMask() & ((1u << (unsigned) count) - 1u)) != 0;
        const auto styles = param::satStyleNames();
        const auto popupShown = popup->isVisible() ? popup->getBand() : -1;

        for (int b = 0; b < count; ++b)
        {
            const auto band = controller.getBand (b);
            const auto area = bandArea (b);
            const auto isSelected = b == selected;
            const auto heard = ! soloActive || controller.isSoloed (b);
            const auto dim = heard ? 1.0f : 0.4f;

            if (isSelected)
            {
                g.setColour (copper.withAlpha (0.07f));
                g.fillRect (area);
            }

            // Drive.
            const auto fill = driveFillHeight (band.driveDb);
            if (fill > 0.5f)
            {
                const auto colour = band.bypassed ? c.textDim.withAlpha (0.12f) : copper.withAlpha ((isSelected ? 0.32f : 0.16f) * dim);
                g.setColour (colour);
                g.fillRect (area.withTop (height - fill));
            }

            // Level line, and the handle of the selected band.
            const auto inset = juce::jmin (20.0f, area.getWidth() * 0.15f);
            const auto y = yForLevel (band.levelDb);
            g.setColour (c.text.withAlpha ((isSelected ? 1.0f : 0.45f) * dim));
            g.drawLine (area.getX() + inset, y, area.getRight() - inset, y, 2.0f);
            if (isSelected)
                g.fillEllipse (juce::Rectangle<float> (handleRadius * 2.0f, handleRadius * 2.0f).withCentre (levelHandle (b)));

            // Modulated level: where it is taken now, in the source's colour.
            if (modulation.levelConnected[(size_t) b])
            {
                const auto colour = modulation.levelColour[(size_t) b].withMultipliedAlpha (dim);
                const auto cx = area.getCentreX();
                if (modulation.levelNowDb[(size_t) b] > -100.0f)
                {
                    const auto y2 = yForLevel (modulation.levelNowDb[(size_t) b]);
                    g.setColour (colour.withMultipliedAlpha (0.95f));
                    g.drawLine (area.getX() + inset, y2, area.getRight() - inset, y2, 2.0f);
                    if (std::abs (y2 - y) > 3.0f)
                    {
                        const float dashes[] = { 2.0f, 2.0f };
                        g.drawDashedLine ({ cx, y, cx, y2 }, dashes, 2, 1.5f);
                    }
                    g.fillEllipse (juce::Rectangle<float> (7.2f, 7.2f).withCentre ({ cx, y2 }));
                }
                else
                {
                    g.setColour (colour);
                    g.fillEllipse (juce::Rectangle<float> (5.4f, 5.4f).withCentre ({ area.getRight() - inset + 6.0f, y }));
                }
            }

            // Name, style and drive (the band with the mini panel shows them there).
            auto label = area.reduced (12.0f, 0.0f).withTrimmedTop (9.0f);
            if (b != popupShown && label.getWidth() > 10.0f)
            {
                const auto name = juce::String (b + 1) + text (" \xc2\xb7 ") + styles[(int) band.style];
                g.setColour ((isSelected ? copper.interpolatedWith (c.text, 0.5f) : c.textSecondary).withMultipliedAlpha (dim));
                g.setFont (isSelected ? theme.ui (11.0f, Weight::semiBold) : theme.ui (11.0f));
                g.drawText (name, label.removeFromTop (14.0f), juce::Justification::centredLeft, true);

                auto second = band.bypassed ? juce::String ("Bypass") : driveText (band.driveDb);
                if (controller.isSoloed (b))
                    second << text (" \xc2\xb7 Solo");
                g.setColour ((isSelected ? c.textSecondary : c.textMuted).withMultipliedAlpha (dim));
                g.setFont (theme.mono (10.0f));
                g.drawText (second, label.removeFromTop (14.0f), juce::Justification::centredLeft, true);
            }
        }

        // Crossovers: the line, its slope button in the middle and its frequency at the bottom.
        const auto crossovers = controller.getCrossovers();
        for (int j = 0; j < count - 1; ++j)
        {
            const auto x = xForFrequency (crossovers[(size_t) j]);
            const auto active = j == hoveredCrossover || (drag == Drag::crossover && j == dragTarget);
            g.setColour (active ? theme.emphasised (copper, 0.3f) : copper);
            g.drawLine (x, 0.0f, x, height, active ? 2.0f : 1.5f);

            const auto button = slopeButton (j);
            const auto hot = j == hoveredSlope || j == slopeMenuCrossover;
            g.setColour (hot ? c.elevatedHigh : c.elevated);
            g.fillRoundedRectangle (button, 4.0f);
            g.setColour (hot ? theme.emphasised (copper, 0.3f) : copper);
            g.drawRoundedRectangle (button.reduced (0.5f), 4.0f, 1.0f);
            drawSlopeIcon (g, button.reduced (6.0f, 5.0f), controller.getSlopeIndex (j), hot ? c.textBright : c.textSecondary);

            // Modulated: the range it moves in, where it is now and its dot.
            if (modulation.crossoverConnected[(size_t) j])
            {
                const auto colour = modulation.crossoverColour[(size_t) j];
                const auto x0 = xForFrequency (modulation.crossoverLowHz[(size_t) j]);
                const auto x1 = xForFrequency (modulation.crossoverHighHz[(size_t) j]);
                const auto bottom = button.getY() - 6.0f;
                if (x1 - x0 > 1.0f)
                {
                    g.setColour (colour.withAlpha (0.10f));
                    g.fillRect (juce::Rectangle<float> (x0, 22.0f, x1 - x0, bottom - 22.0f));
                    g.setColour (colour.withAlpha (0.8f));
                    g.drawLine (x0, bottom, x1, bottom, 2.0f);
                }
                if (modulation.crossoverNowHz[(size_t) j] > 0.0)
                {
                    const auto xn = xForFrequency (modulation.crossoverNowHz[(size_t) j]);
                    g.setColour (colour.withAlpha (0.9f));
                    g.drawLine (xn, 22.0f, xn, bottom, 1.5f);
                }
                g.setColour (colour);
                g.fillEllipse (crossoverModulationDot (j));
            }

            if (typedCrossover == j && crossoverEditor != nullptr)
                continue;
            g.setColour (active ? theme.emphasised (copper, 0.4f) : copper.interpolatedWith (c.text, 0.25f));
            g.setFont (theme.mono (10.0f));
            g.drawText (format::frequency (crossovers[(size_t) j]), crossoverLabel (j), juce::Justification::centredLeft, false);
        }
    }

    g.setColour (c.borderSubtle);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);
}

void SatDisplay::resized()
{
    updatePopup();
    if (crossoverEditor != nullptr && typedCrossover >= 0)
        crossoverEditor->setBounds (crossoverLabel (typedCrossover).expanded (10.0f, 3.0f).toNearestInt());
}

//==============================================================================
void SatDisplay::mouseMove (const juce::MouseEvent& e)
{
    const auto slope = slopeButtonAt (e.position);
    const auto crossover = slope >= 0 ? -1 : crossoverAt (e.position);
    const auto band = bandAt (e.position);

    setMouseCursor (slope >= 0      ? juce::MouseCursor::PointingHandCursor
                    : crossover >= 0 ? juce::MouseCursor::LeftRightResizeCursor
                                     : juce::MouseCursor::UpDownResizeCursor);

    if (slope != hoveredSlope || crossover != hoveredCrossover || band != hoveredBand)
    {
        hoveredSlope = slope;
        hoveredCrossover = crossover;
        hoveredBand = band;
        updatePopup();
        repaint();
    }
}

void SatDisplay::mouseExit (const juce::MouseEvent& e)
{
    hoveredCrossover = hoveredBand = hoveredSlope = -1;
    // Into the mini panel (a child): it stays on its band; anywhere else, it goes back to the selected one.
    const auto local = (e.position - popup->getPosition().toFloat()).roundToInt();
    if (popup->isVisible() && popup->hitTest (local.x, local.y))
        popup->setHovered (true, e.position);
    updatePopup();
    repaint();
}

juce::String SatDisplay::getTooltip()
{
    if (hoveredSlope >= 0 && hoveredSlope < controller.getNumBands() - 1)
        return "Crossover " + juce::String (hoveredSlope + 1) + text (" \xc2\xb7 ") + slopeText (controller.getSlopeIndex (hoveredSlope))
               + text ("\nPendiente del corte entre las bandas ") + juce::String (hoveredSlope + 1) + " y "
               + juce::String (hoveredSlope + 2) + text (". Clic: elegirla; rueda: cambiarla; clic derecho: modular el crossover. "
                                                       "Con cualquier pendiente, las bandas sin procesar suman la se\xc3\xb1" "al original.");
    if (hoveredCrossover >= 0 && hoveredCrossover < controller.getNumBands() - 1)
        return "Crossover " + juce::String (hoveredCrossover + 1) + text (" \xc2\xb7 ")
               + format::frequency (controller.getCrossovers()[(size_t) hoveredCrossover])
               + text ("\nArrastra para moverlo; doble clic para escribir la frecuencia. Clic derecho: modularlo.");
    // What the line under the band card used to say, before the modulation row took its place (design 08).
    if (hoveredBand >= 0 && hoveredBand < controller.getNumBands())
        return "Banda " + juce::String (hoveredBand + 1)
               + text ("\nArriba o abajo: drive \xc2\xb7 doble clic: la divide ah\xc3\xad \xc2\xb7 el punto de su l\xc3\xadnea: "
                       "nivel \xc2\xb7 rueda: drive en pasos.");
    return {};
}

void SatDisplay::setModulation (const Modulation& newModulation)
{
    if (newModulation == modulation)
        return;
    modulation = newModulation;
    repaint();
}

juce::Rectangle<float> SatDisplay::crossoverModulationDot (int crossover) const
{
    const auto x = xForFrequency (controller.getCrossovers()[(size_t) crossover]);
    // Left of the line: the band on the right starts its name just after it.
    return juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ x - 9.0f, 9.0f });
}

void SatDisplay::mouseDown (const juce::MouseEvent& e)
{
    if (crossoverEditor != nullptr)
        finishTypingCrossover();

    // Modulation of a crossover: its dot opens its connections, a right click offers to connect.
    for (int j = 0; j < controller.getNumBands() - 1; ++j)
        if (modulation.crossoverConnected[(size_t) j] && onCrossoverModulationClicked != nullptr
            && crossoverModulationDot (j).expanded (4.0f).contains (e.position))
        {
            drag = Drag::none;
            onCrossoverModulationClicked (j);
            return;
        }
    if (e.mods.isPopupMenu() && onCrossoverPopupMenu != nullptr)
    {
        const auto slope = slopeButtonAt (e.position);
        const auto crossover = slope >= 0 ? slope : crossoverAt (e.position);
        if (crossover >= 0)
        {
            drag = Drag::none;
            pressedSlope = -1;
            onCrossoverPopupMenu (crossover);
            return;
        }
    }

    drag = Drag::none;
    dragTarget = -1;
    pressedSlope = -1;
    lastDragY = dragStartY = e.position.y;

    if (const auto slope = slopeButtonAt (e.position); slope >= 0)
    {
        pressedSlope = slope;
        pressX = e.position.x;
        return;
    }

    if (const auto crossover = crossoverAt (e.position); crossover >= 0)
    {
        drag = Drag::crossover;
        dragTarget = crossover;
        dragOffsetX = xForFrequency (controller.getCrossovers()[(size_t) crossover]) - e.position.x;
        controller.beginCrossoverGesture (crossover);
        repaint();
        return;
    }

    const auto band = bandAt (e.position);

    if (band == controller.getSelectedBand() && levelHandle (band).getDistanceFrom (e.position) <= handleRadius + 4.0f)
    {
        drag = Drag::level;
        dragTarget = band;
        dragStartValue = controller.getBand (band).levelDb;
        controller.beginGesture (band, SatField::level);
        updatePopup();
        return;
    }

    controller.setSelectedBand (band);
    drag = Drag::drive;
    dragTarget = band;
    dragStartValue = controller.getBand (band).driveDb;
    controller.beginGesture (band, SatField::drive);
    updatePopup();
    repaint();
}

void SatDisplay::mouseDrag (const juce::MouseEvent& e)
{
    const auto fine = e.mods.isCtrlDown() || e.mods.isCommandDown() || e.mods.isShiftDown();

    // Dragging a slope button sideways moves its crossover, like the line.
    if (pressedSlope >= 0 && std::abs (e.position.x - pressX) > 3.0f)
    {
        drag = Drag::crossover;
        dragTarget = pressedSlope;
        dragOffsetX = xForFrequency (controller.getCrossovers()[(size_t) pressedSlope]) - pressX;
        pressedSlope = -1;
        controller.beginCrossoverGesture (dragTarget);
    }

    switch (drag)
    {
        case Drag::crossover:
            controller.setCrossoverInGesture (dragTarget, frequencyForX (e.position.x + dragOffsetX));
            break;

        case Drag::drive:
        {
            const auto delta = (lastDragY - e.position.y) / pixelsForFullDrive * sat::maxDriveDb * (fine ? 0.1f : 1.0f);
            dragStartValue = juce::jlimit (0.0f, sat::maxDriveDb, dragStartValue + delta);
            controller.setValueInGesture (dragTarget, SatField::drive, dragStartValue);
            break;
        }

        case Drag::level:
        {
            const auto dbPerPixel = 2.0f * sat::maxLevelDb / ((float) getHeight() - levelBottomGap - levelTop);
            const auto delta = (lastDragY - e.position.y) * dbPerPixel * (fine ? 0.1f : 1.0f);
            dragStartValue = juce::jlimit (-sat::maxLevelDb, sat::maxLevelDb, dragStartValue + delta);
            controller.setValueInGesture (dragTarget, SatField::level, dragStartValue);
            break;
        }

        case Drag::none:
            break;
    }

    lastDragY = e.position.y;
    updatePopup();
    repaint();
}

void SatDisplay::mouseUp (const juce::MouseEvent&)
{
    if (pressedSlope >= 0)
    {
        const auto crossover = pressedSlope;
        pressedSlope = -1;
        openSlopeMenu (crossover);
        return;
    }

    switch (drag)
    {
        case Drag::crossover: controller.endCrossoverGesture (dragTarget); break;
        case Drag::drive:     controller.endGesture (dragTarget, SatField::drive); break;
        case Drag::level:     controller.endGesture (dragTarget, SatField::level); break;
        case Drag::none:      break;
    }
    drag = Drag::none;
    dragTarget = -1;
    updatePopup();
    repaint();
}

void SatDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (slopeButtonAt (e.position) >= 0)
        return;
    if (const auto crossover = crossoverAt (e.position); crossover >= 0)
    {
        beginTypingCrossover (crossover);
        return;
    }
    const auto selected = controller.getSelectedBand();
    if (levelHandle (selected).getDistanceFrom (e.position) <= handleRadius + 4.0f)
        return;

    // Anywhere else in a band: a new band splits it right there (as the + of Saturn 2).
    if (controller.addBandAt (frequencyForX (e.position.x)) >= 0)
    {
        hoveredBand = bandAt (e.position);
        updatePopup();
        repaint();
    }
}

void SatDisplay::stepSlope (int crossover, int steps)
{
    if (crossover < 0 || crossover >= controller.getNumBands() - 1 || steps == 0)
        return;
    controller.setSlopeIndex (crossover, controller.getSlopeIndex (crossover) + (steps > 0 ? 1 : -1));
    repaint();
}

juce::PopupMenu SatDisplay::buildSlopeMenu (int crossover) const
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Crossover " + juce::String (crossover + 1));
    const auto current = controller.getSlopeIndex (crossover);
    for (int s = 0; s < (int) dsp::sat::crossoverSlopes.size(); ++s)
        menu.addItem (s + 1, slopeText (s), true, s == current);
    return menu;
}

void SatDisplay::handleSlopeMenuResult (int crossover, int result)
{
    slopeMenuCrossover = -1;
    if (result >= 1 && result <= (int) dsp::sat::crossoverSlopes.size() && crossover < controller.getNumBands() - 1)
        controller.setSlopeIndex (crossover, result - 1);
    repaint();
}

void SatDisplay::openSlopeMenu (int crossover)
{
    slopeMenuCrossover = crossover;
    repaint();
    const auto area = localAreaToGlobal (slopeButton (crossover).toNearestInt());
    buildSlopeMenu (crossover).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (area),
                                              [safe = juce::Component::SafePointer<SatDisplay> (this), crossover] (int result)
                                              {
                                                  if (safe != nullptr)
                                                      safe->handleSlopeMenuResult (crossover, result);
                                              });
}

void SatDisplay::wheel (int band, float delta, bool fine)
{
    if (band < 0 || ! (std::abs (delta) > 0.0f))
        return;
    const auto step = (fine ? fineWheelStepDb : wheelStepDb) * (delta > 0.0f ? 1.0f : -1.0f);
    const auto drive = controller.getBand (band).driveDb;
    // Whole steps, so a few notches always land on round values.
    const auto stepSize = fine ? fineWheelStepDb : wheelStepDb;
    const auto target = juce::jlimit (0.0f, sat::maxDriveDb, std::round ((drive + step) / stepSize) * stepSize);
    controller.setValue (band, SatField::drive, target);
}

void SatDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& details)
{
    const auto delta = details.isReversed ? -details.deltaY : details.deltaY;
    if (const auto slope = slopeButtonAt (e.position); slope >= 0)
    {
        if (std::abs (delta) > 0.0f)
            stepSlope (slope, delta > 0.0f ? 1 : -1);
        return;
    }
    wheel (bandAt (e.position), delta, e.mods.isShiftDown());
    repaint();
}

bool SatDisplay::keyPressed (const juce::KeyPress& key)
{
    // Only the keys the display uses: everything else goes on to FL Studio (the space bar…).
    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) && controller.canRemoveBand())
    {
        controller.removeBand (controller.getSelectedBand());
        hoveredBand = -1;
        updatePopup();
        repaint();
        return true;
    }
    return false;
}

//==============================================================================
void SatDisplay::beginTypingCrossover (int crossover)
{
    if (crossover < 0 || crossover >= controller.getNumBands() - 1)
        return;

    typedCrossover = crossover;
    crossoverEditor = std::make_unique<juce::TextEditor>();
    auto& editor = *crossoverEditor;
    editor.setTitle ("Frecuencia del crossover");
    editor.setFont (themeOf (*this).mono (11.0f));
    editor.setJustification (juce::Justification::centred);
    editor.setText (format::frequency (controller.getCrossovers()[(size_t) crossover]), false);
    editor.onReturnKey = [this] { finishTypingCrossover(); };
    editor.onEscapeKey = [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SatDisplay> (this)]
                                         {
                                             if (safe != nullptr)
                                             {
                                                 safe->crossoverEditor.reset();
                                                 safe->typedCrossover = -1;
                                                 safe->repaint();
                                             }
                                         });
    };
    editor.onFocusLost = [this] { finishTypingCrossover(); };
    addAndMakeVisible (editor);
    resized();
    editor.grabKeyboardFocus();
    editor.selectAll();
    repaint();
}

void SatDisplay::applyTypedCrossover (int crossover, const juce::String& typed)
{
    const auto hz = format::parseFrequency (typed);
    if (hz > 0.0 && std::isfinite (hz))
        controller.setCrossover (crossover, hz);
}

void SatDisplay::finishTypingCrossover()
{
    if (crossoverEditor == nullptr)
        return;
    applyTypedCrossover (typedCrossover, crossoverEditor->getText());
    typedCrossover = -1;

    // The editor may be calling us from one of its own callbacks: delete it afterwards.
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SatDisplay> (this),
                                      editor = std::shared_ptr<juce::TextEditor> (crossoverEditor.release())] () mutable
                                     {
                                         editor.reset();
                                         if (safe != nullptr)
                                             safe->repaint();
                                     });
}

} // namespace pm::ui
