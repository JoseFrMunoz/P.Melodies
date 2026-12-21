// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/sat/ModulationRow.h"

#include "PluginProcessor.h"
#include "core/SatModulationStore.h"
#include "core/ValueFormat.h"
#include "dsp/mod/EnvelopeGenerator.h"
#include "ui/Icons.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

using namespace sat::mod;
} // namespace

//==============================================================================
namespace modview
{
juce::String sourceName (int source) { return text (sat::mod::sourceName (source)); }

juce::String inputName (int input)
{
    if (input == inputMain)
        return "Entrada";
    if (input == inputSidechain)
        return "Sidechain";
    return "Banda " + juce::String (input - inputBand0 + 1);
}

juce::StringArray inputChoices (int numBands)
{
    juce::StringArray choices { "Entrada", "Sidechain" };
    for (int b = 0; b < numBands; ++b)
        choices.add ("Banda " + juce::String (b + 1));
    return choices;
}

juce::String summary (const Settings& settings, int source)
{
    const auto input = inputName (settings.input (source));
    if (isFollower (source))
        return input + text (" \xc2\xb7 ") + (settings.followers[(size_t) source].transient ? "transitorio" : "envolvente");
    const auto& g = settings.generators[(size_t) (source - maxFollowers)];
    return input + text (" \xc2\xb7 ") + format::number (g.thresholdDb, 0, true) + " dB";
}

juce::Path generatorShape (juce::Rectangle<float> area, float sustain, float attackSlope, float decaySlope, float releaseSlope)
{
    using G = dsp::mod::EnvelopeGenerator;
    const auto bottom = area.getBottom() - 3.0f, top = area.getY() + 3.0f;
    const auto susY = bottom - (bottom - top) * juce::jlimit (0.0f, 1.0f, sustain);
    const auto x = area.getX(), w = area.getWidth();

    juce::Path p;
    p.startNewSubPath (x + 2.0f, bottom);
    const auto segment = [&p] (float x0, float x1, float y0, float y1, float slope)
    {
        for (int i = 1; i <= 12; ++i)
        {
            const auto u = (float) i / 12.0f;
            p.lineTo (x0 + (x1 - x0) * u, y0 + (y1 - y0) * G::curve (u, G::maxCurve * slope));
        }
    };
    segment (x + 2.0f, x + w * 0.2f, bottom, top, attackSlope);
    segment (x + w * 0.2f, x + w * 0.42f, top, susY, decaySlope);
    p.lineTo (x + w * 0.7f, susY);
    segment (x + w * 0.7f, x + w - 3.0f, susY, bottom, releaseSlope);
    return p;
}

juce::Path followerTrace (juce::Rectangle<float> area, const Monitor& monitor, int source, int points)
{
    juce::Path p;
    const auto count = monitor.getHistoryCount();
    const auto running = monitor.sources[(size_t) source].running.load (std::memory_order_relaxed);
    const auto available = (int) juce::jmin ((std::uint32_t) Monitor::historyLength, count);
    const auto bottom = area.getBottom() - 2.0f;
    const auto span = area.getHeight() - 5.0f;
    // The whole history (2 s), whatever the number of points: each point is the highest of its stretch.
    const auto perPoint = (float) Monitor::historyLength / (float) juce::jmax (1, points);
    for (int i = 0; i < points; ++i)
    {
        const auto x = area.getX() + area.getWidth() * (float) i / (float) juce::jmax (1, points - 1);
        auto value = 0.0f;
        const auto newest = (int) std::round ((float) (points - 1 - i) * perPoint);
        const auto oldest = juce::jmax (newest, (int) std::round ((float) (points - i) * perPoint) - 1);
        for (auto back = newest; running && back <= oldest && back < available; ++back)
            value = juce::jmax (value, juce::jlimit (0.0f, 1.0f, monitor.historyOutputAt (source, count - 1 - (std::uint32_t) back)));
        const auto y = bottom - value * span;
        if (i == 0)
            p.startNewSubPath (x, y);
        else
            p.lineTo (x, y);
    }
    return p;
}

void drawSourceDot (juce::Graphics& g, juce::Point<float> centre, juce::Colour colour)
{
    g.setColour (colour.withAlpha (0.35f));
    g.drawEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (centre), 1.2f);
    g.setColour (colour);
    g.fillEllipse (juce::Rectangle<float> (9.2f, 9.2f).withCentre (centre));
}
} // namespace modview

//==============================================================================
/** One source: its dot, a live thumbnail, its name and what it hears. */
class ModulationRow::Chip final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Chip (ModulationRow& r, int s) : row (r), source (s)
    {
        setTitle (modview::sourceName (source));
        setTooltip (modview::sourceName (source)
                    + text ("\nClic: abre su editor. Arrastra su punto de color hasta un mando para conectarlo. "
                            "Clic derecho: quitarla."));
        setRepaintsOnMouseActivity (true);
    }

    int getSource() const noexcept { return source; }

    void paint (juce::Graphics& g) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        const auto colour = theme.modulationColour (source);
        const auto selected = row.selected == source;
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

        g.setColour (selected || isMouseOver() ? c.elevated : c.panelRaised);
        g.fillRoundedRectangle (bounds, theme.metrics.radiusCard);
        g.setColour (selected ? colour : (isMouseOver() ? c.borderHover : c.border));
        g.drawRoundedRectangle (bounds, theme.metrics.radiusCard, 1.0f);

        modview::drawSourceDot (g, { 14.0f, (float) getHeight() * 0.5f }, colour);

        const auto w = getWidth();
        auto x = 28.0f;
        if (w >= 150)
        {
            // Live thumbnail.
            const auto thumb = juce::Rectangle<float> (28.5f, 7.5f, 36.0f, 25.0f);
            g.setColour (c.window);
            g.fillRoundedRectangle (thumb, 4.0f);
            g.setColour (c.borderSubtle);
            g.drawRoundedRectangle (thumb, 4.0f, 1.0f);
            const auto& m = row.store.get();
            juce::Path p;
            if (isFollower (source))
            {
                p = modview::followerTrace (thumb.reduced (2.5f, 1.0f), row.processor.getSaturationMonitor(), source, 32);
            }
            else
            {
                const auto& gen = m.generators[(size_t) (source - maxFollowers)];
                p = modview::generatorShape (thumb.reduced (1.5f, 0.5f), gen.sustain, gen.attackSlope, gen.decaySlope, gen.releaseSlope);
            }
            g.setColour (colour);
            g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            x = 72.0f;
        }

        const auto textWidth = (float) w - x - 6.0f;
        if (w >= 100)
        {
            g.setColour (c.text);
            g.setFont (theme.ui (12.0f, Weight::medium));
            g.drawText (modview::sourceName (source), juce::Rectangle<float> (x, 4.0f, textWidth, 16.0f), juce::Justification::centredLeft, true);
            g.setColour (c.textMuted);
            g.setFont (theme.ui (10.5f));
            g.drawText (modview::summary (row.store.get(), source), juce::Rectangle<float> (x, 20.0f, textWidth, 16.0f),
                        juce::Justification::centredLeft, true);
        }
        else
        {
            // Narrow: "Seg. 1", "Gen. 1".
            const auto shortName = (isFollower (source) ? "Seg. " : "Gen. ")
                                   + juce::String ((isFollower (source) ? source : source - maxFollowers) + 1);
            g.setColour (c.text);
            g.setFont (theme.ui (11.5f, Weight::medium));
            g.drawText (shortName, juce::Rectangle<float> (x, 0.0f, textWidth, (float) getHeight()), juce::Justification::centredLeft, true);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (e.position.x < 28.0f ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::PointingHandCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        connecting = false;
        pressPosition = e.position;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            return;
        const auto inRow = e.getEventRelativeTo (&row).position;
        if (! connecting && e.position.getDistanceFrom (pressPosition) > 4.0f)
        {
            connecting = true;
            if (row.onConnectStarted)
                row.onConnectStarted (source);
        }
        if (connecting && row.onConnectMoved)
            row.onConnectMoved (source, inRow);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (connecting)
        {
            connecting = false;
            if (row.onConnectEnded)
                row.onConnectEnded (source, e.getEventRelativeTo (&row).position);
            return;
        }
        if (! getLocalBounds().contains (e.getPosition()))
            return;
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu menu;
            menu.addItem (1, "Quitar " + modview::sourceName (source));
            juce::Component::SafePointer<ModulationRow> safeRow (&row);
            const auto s = source;
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                                [safeRow, s] (int result)
                                {
                                    if (safeRow != nullptr && result == 1)
                                        safeRow->removeSource (s);
                                });
            return;
        }
        if (row.onSourceClicked)
            row.onSourceClicked (source);
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler> (
            *this, juce::AccessibilityRole::button,
            juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this]
            {
                if (row.onSourceClicked)
                    row.onSourceClicked (source);
            }));
    }

private:
    ModulationRow& row;
    const int source;
    bool connecting = false;
    juce::Point<float> pressPosition;
};

//==============================================================================
ModulationRow::ModulationRow (PMelodiesProcessor& p)
    : processor (p), store (p.getSatModulation()), addButton (text ("Modulaci\xc3\xb3n"))
{
    setTitle (text ("Modulaci\xc3\xb3n"));
    addButton.setButtonText (text ("Modulaci\xc3\xb3n"));
    addButton.setIcon (icons::Icon::plus);
    addButton.setTooltip (text ("A\xc3\xb1" "adir modulaci\xc3\xb3n\nUn seguidor de envolvente (sigue el volumen de una se\xc3\xb1" "al) o un "
                                "generador de envolvente (dibuja una curva cuando la se\xc3\xb1" "al pasa de un umbral). Hasta 4 de cada tipo."));
    addButton.onClick = [this]
    {
        if (onAddClicked)
            onAddClicked();
    };
    addAndMakeVisible (addButton);
    refresh();
}

ModulationRow::~ModulationRow() = default;

juce::Component& ModulationRow::getChip (int index) const { return *chips[(size_t) index]; }

int ModulationRow::getChipSource (int index) const { return chips[(size_t) index]->getSource(); }

juce::Component* ModulationRow::findChip (int source) const
{
    for (const auto& chip : chips)
        if (chip->getSource() == source)
            return chip.get();
    return nullptr;
}

juce::Point<float> ModulationRow::getDotPosition (int source) const
{
    if (const auto* chip = findChip (source))
        return { (float) chip->getX() + 14.0f, (float) chip->getBounds().getCentreY() };
    return {};
}

void ModulationRow::setSelectedSource (int source)
{
    if (selected == source)
        return;
    selected = source;
    for (auto& chip : chips)
        chip->repaint();
}

void ModulationRow::removeSource (int source)
{
    store.edit ([source] (Settings& m) { m.removeSource (source); });
    if (processor.getSaturationListenSource() == source)
        processor.setSaturationListenSource (-1);
    refresh();
}

juce::String ModulationRow::getHint() const
{
    const auto& m = store.get();
    if (! m.hasSources())
        return text ("Sin modulaciones. A\xc3\xb1" "ade un seguidor o un generador de envolvente y arrastra su punto hasta un mando.");
    for (const auto& slot : m.slots)
        if (slot.exists)
            return {};
    return "Arrastra el punto de color hasta un mando para conectarlo";
}

void ModulationRow::rebuildChips()
{
    chips.clear();
    for (const auto s : shownSources)
    {
        chips.push_back (std::make_unique<Chip> (*this, s));
        addAndMakeVisible (*chips.back());
    }
    resized();
    repaint();
}

void ModulationRow::refresh()
{
    const auto& m = store.get();
    std::vector<int> sources;
    for (int s = 0; s < maxSources; ++s)
        if (m.sourceExists (s))
            sources.push_back (s);

    if (sources != shownSources)
    {
        shownSources = std::move (sources);
        rebuildChips();
    }
    else
    {
        for (auto& chip : chips)
            chip->repaint();
    }

    auto followers = 0, generators = 0;
    for (const auto s : shownSources)
        (isFollower (s) ? followers : generators)++;
    addButton.setEnabled (followers < maxFollowers || generators < maxGenerators);
    repaint (hintArea);
}

void ModulationRow::resized()
{
    auto area = getLocalBounds();
    labelArea = area.removeFromLeft (labelWidth);

    const auto n = (int) chips.size();
    const auto room = area.getWidth() - addWidth - chipGap;
    const auto w = n > 0 ? juce::jmin (chipWidth, (room - chipGap * (n - 1)) / n) : 0;
    auto x = area.getX();
    for (auto& chip : chips)
    {
        chip->setBounds (x, area.getY(), w, area.getHeight());
        x += w + chipGap;
    }
    addButton.setBounds (x, area.getCentreY() - 14, addWidth, 28);
    hintArea = juce::Rectangle<int> (addButton.getRight() + 14, area.getY(), juce::jmax (0, area.getRight() - addButton.getRight() - 14),
                                     area.getHeight());
}

void ModulationRow::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    g.setColour (c.textMuted);
    g.setFont (theme.label());
    g.drawText (text ("MODULACI\xc3\x93N"), labelArea, juce::Justification::centredLeft, false);

    if (const auto hint = getHint(); hint.isNotEmpty() && hintArea.getWidth() > 40)
    {
        g.setFont (theme.ui (11.5f));
        g.drawFittedText (hint, hintArea, juce::Justification::centredLeft, 2, 1.0f);
    }
}

//==============================================================================
AddSourceMenu::AddSourceMenu()
{
    setTitle (text ("A\xc3\xb1" "adir modulaci\xc3\xb3n"));
    setWantsKeyboardFocus (true);
    setSize (width, menuHeight);
}

void AddSourceMenu::setAvailable (bool follower, bool generator)
{
    followerAvailable = follower;
    generatorAvailable = generator;
    repaint();
}

juce::Rectangle<int> AddSourceMenu::getItemBounds (int item) const
{
    return { 0, 4 + item * itemHeight, width, itemHeight };
}

int AddSourceMenu::itemAt (juce::Point<int> position) const
{
    for (int i = 0; i < 2; ++i)
        if (getItemBounds (i).contains (position))
            return i;
    return -1;
}

void AddSourceMenu::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (c.elevatedHigh);
    g.fillRect (bounds);
    g.setColour (c.borderHover);
    g.drawRect (bounds, 1.0f);

    const char* titles[] = { "Seguidor de envolvente", "Generador de envolvente" };
    const char* lines[] = { "Sigue el volumen de una se\xc3\xb1" "al", "Dibuja una curva cuando la se\xc3\xb1" "al pasa de un umbral" };

    for (int i = 0; i < 2; ++i)
    {
        const auto item = getItemBounds (i).toFloat();
        const auto available = isAvailable (i == 1);
        if (i == hovered && available)
        {
            g.setColour (c.elevated);
            g.fillRect (item.reduced (1.0f, 0.0f));
        }
        const auto alpha = available ? 1.0f : 0.4f;
        const auto icon = juce::Rectangle<float> (12.5f, item.getY() + 8.5f, 28.0f, 20.0f);
        g.setColour (c.window.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (icon, 4.0f);
        g.setColour (c.borderSubtle.withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (icon, 4.0f, 1.0f);

        juce::Path p;
        if (i == 0)
        {
            // A sketch of an envelope following hits.
            const auto a = icon.reduced (3.0f, 3.0f);
            p.startNewSubPath (a.getX(), a.getBottom() - 4.0f);
            const float ys[] = { 0.55f, 0.1f, 0.5f, 0.62f, 0.15f, 0.52f, 0.6f, 0.2f, 0.5f };
            for (int k = 0; k < 9; ++k)
                p.lineTo (a.getX() + a.getWidth() * (float) (k + 1) / 9.0f, a.getY() + a.getHeight() * ys[k]);
            g.setColour (c.modFollower.withMultipliedAlpha (alpha));
        }
        else
        {
            p = modview::generatorShape (icon.reduced (1.0f, 1.0f), 0.45f, -0.4f, -0.4f, -0.4f);
            g.setColour (c.modGenerator.withMultipliedAlpha (alpha));
        }
        g.strokePath (p, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour ((i == hovered && available ? c.text : c.textSecondary).withMultipliedAlpha (alpha));
        g.setFont (theme.ui (12.5f));
        g.drawText (text (titles[i]), juce::Rectangle<float> (52.0f, item.getY() + 5.0f, item.getWidth() - 60.0f, 17.0f),
                    juce::Justification::centredLeft, true);
        g.setColour (c.textMuted.withMultipliedAlpha (alpha));
        g.setFont (theme.ui (11.0f));
        g.drawText (text (lines[i]), juce::Rectangle<float> (52.0f, item.getY() + 22.0f, item.getWidth() - 60.0f, 15.0f),
                    juce::Justification::centredLeft, true);
    }

    const auto separatorY = 4.0f + 2.0f * itemHeight + 4.0f;
    g.setColour (c.border);
    g.fillRect (6.0f, separatorY, bounds.getWidth() - 12.0f, 1.0f);
    g.setColour (c.textDim);
    g.setFont (theme.ui (11.0f));
    g.drawText ("Hasta 4 de cada tipo", juce::Rectangle<float> (52.0f, separatorY + 5.0f, bounds.getWidth() - 60.0f, 22.0f),
                juce::Justification::centredLeft, false);
}

void AddSourceMenu::mouseMove (const juce::MouseEvent& e)
{
    const auto item = itemAt (e.getPosition());
    if (item != hovered)
    {
        hovered = item;
        repaint();
    }
}

void AddSourceMenu::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

void AddSourceMenu::mouseUp (const juce::MouseEvent& e)
{
    const auto item = itemAt (e.getPosition());
    if (item >= 0 && isAvailable (item == 1) && onChoose)
        onChoose (item == 1);
}

bool AddSourceMenu::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (onClose)
            onClose();
        return true;
    }
    return false;
}

} // namespace pm::ui
