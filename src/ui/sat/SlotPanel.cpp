// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/sat/SlotPanel.h"

#include "core/SatModulationStore.h"
#include "core/ValueFormat.h"
#include "ui/sat/ModulationRow.h"
#include "ui/sat/ModulationTargets.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
using namespace sat::mod;

juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

void dontTakeFocus (juce::Component& c)
{
    c.setWantsKeyboardFocus (false);
    c.setMouseClickGrabsKeyboardFocus (false);
}

// Geometry of design 08-05 (relative to the panel).
constexpr int headerHeight = 28;
constexpr int firstRowCentre = 43;
constexpr int rowStep = 26;
constexpr int indent = 16;
constexpr int barX = 146;
constexpr int barWidth = 82;
constexpr int footerHeight = 22;

// Menu ids of ⋯: modulate the amount of slot k with source s, remove all.
constexpr int moreRemoveAll = 1;
constexpr int moreMetaBase = 1000; // + 16 · row slot + source
} // namespace

//==============================================================================
/** + or −: the sign of the connection. */
class SlotPanel::SignButton final : public juce::Button
{
public:
    SignButton() : juce::Button ("Signo") { dontTakeFocus (*this); }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (isMouseOver ? theme.emphasised (c.elevatedHigh, 0.08f) : c.elevatedHigh);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (isMouseOver ? c.borderHover : c.border);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (c.text);
        g.setFont (theme.mono (12.0f));
        g.drawText (getToggleState() ? format::unicodeMinus() : juce::String ("+"), getLocalBounds(), juce::Justification::centred,
                    false);
    }
};

/** The amount: a bar from 0 to 100 %, with the value it is modulated to now (one level, §12). */
class SlotPanel::AmountBar final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit AmountBar (juce::Colour c) : colour (c)
    {
        setTitle ("Cantidad");
        setTooltip (text ("Cantidad\nCu\xc3\xa1nto mueve la fuente el mando: 100 % recorre todo su rango. Clic o arrastra; doble "
                          "clic: 50 %."));
        setRepaintsOnMouseActivity (true);
    }

    std::function<void (float)> onChange;
    float amount = 0.5f;
    float now = -1.0f;
    bool enabled = true;

    float amountForX (float x) const
    {
        return juce::jlimit (0.0f, 1.0f, (x - 4.0f) / juce::jmax (1.0f, (float) getWidth() - 8.0f));
    }

    void paint (juce::Graphics& g) override
    {
        const auto& c = themeOf (*this).colours;
        const auto left = 4.0f, right = (float) getWidth() - 4.0f, y = (float) getHeight() * 0.5f;
        const auto x = left + (right - left) * amount;
        const auto tone = enabled ? colour : c.textDim;
        g.setColour (c.border);
        g.fillRoundedRectangle (left, y - 2.0f, right - left, 4.0f, 2.0f);
        g.setColour (tone);
        g.fillRoundedRectangle (left, y - 2.0f, x - left, 4.0f, 2.0f);
        if (now >= 0.0f && std::abs (now - amount) > 0.005f)
        {
            // Where the modulation of the amount takes it now.
            const auto nx = left + (right - left) * juce::jlimit (0.0f, 1.0f, now);
            g.setColour (tone.withAlpha (0.6f));
            g.fillRect (juce::jmin (x, nx), y - 0.75f, std::abs (nx - x), 1.5f);
            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ nx, y }));
        }
        g.setColour (isMouseOver() || dragging ? c.textBright : c.text);
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ x, y }));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = true;
        set (amountForX (e.position.x));
    }

    void mouseDrag (const juce::MouseEvent& e) override { set (amountForX (e.position.x)); }
    void mouseUp (const juce::MouseEvent&) override
    {
        dragging = false;
        repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { set (0.5f); }

private:
    void set (float value)
    {
        amount = value;
        if (onChange)
            onChange (value);
        repaint();
    }

    const juce::Colour colour;
    bool dragging = false;
};

/** ⋯ in the header. */
class SlotPanel::MoreButton final : public juce::Button
{
public:
    MoreButton() : juce::Button ("Opciones") { dontTakeFocus (*this); }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool) override
    {
        const auto& c = themeOf (*this).colours;
        if (isMouseOver)
        {
            g.setColour (c.elevatedHigh);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
        }
        g.setColour (isMouseOver ? c.textSecondary : c.textMuted);
        const auto centre = getLocalBounds().toFloat().getCentre();
        for (const auto dx : { -5.0f, 0.0f, 5.0f })
            g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (centre.translated (dx, 0.0f)));
    }
};

struct SlotPanel::Row
{
    Row (SlotPanel& panel, int s, bool isMeta, juce::Colour colour)
        : slot (s), meta (isMeta), amount (colour), power ("Activar", icons::Icon::power, 12.0f), remove ("Quitar", icons::Icon::close, 10.0f)
    {
        sign.setTooltip (text ("Signo\n+: la modulaci\xc3\xb3n sube el mando. \xe2\x88\x92: lo baja."));
        power.setTooltip (text ("Activar o desactivar\nApaga la conexi\xc3\xb3n sin perderla."));
        remove.setTooltip (text ("Quitar\nQuita esta conexi\xc3\xb3n (y las que modulan su cantidad)."));
        dontTakeFocus (power);
        dontTakeFocus (remove);

        auto& store = panel.store;
        sign.onClick = [&store, s] { store.edit ([s] (Settings& m) { m.slots[(size_t) s].inverted = ! m.slots[(size_t) s].inverted; }); };
        power.onClick = [&store, s] { store.edit ([s] (Settings& m) { m.slots[(size_t) s].enabled = ! m.slots[(size_t) s].enabled; }); };
        // The row goes on the panel's next refresh, not inside its own click.
        remove.onClick = [&store, s] { store.edit ([s] (Settings& m) { m.removeSlot (s); }); };
        amount.onChange = [&store, s] (float v) { store.edit ([s, v] (Settings& m) { m.slots[(size_t) s].amount = v; }); };

        for (auto* c : std::initializer_list<juce::Component*> { &sign, &amount, &power, &remove })
            panel.addAndMakeVisible (c);
    }

    const int slot;
    const bool meta;
    SignButton sign;
    AmountBar amount;
    IconButton power;
    IconButton remove;
};

//==============================================================================
SlotPanel::SlotPanel (SatModulationStore& s, const Monitor& liveMonitor, Target t) : store (s), monitor (liveMonitor), target (t)
{
    setTitle (modtarget::targetName (store.get(), target));
    more = std::make_unique<MoreButton>();
    more->setTooltip (text ("Opciones\nModular la cantidad de una conexi\xc3\xb3n con otra fuente, o quitarlas todas."));
    more->onClick = [this]
    {
        buildMoreMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (more.get()),
                                       [safe = juce::Component::SafePointer<SlotPanel> (this)] (int result)
                                       {
                                           if (safe != nullptr)
                                               safe->handleMoreMenuResult (result);
                                       });
    };
    addAndMakeVisible (*more);
    rebuild();
}

SlotPanel::~SlotPanel() = default;

juce::Button& SlotPanel::getMoreButton() noexcept { return *more; }

std::vector<std::pair<int, bool>> SlotPanel::currentRows() const
{
    const auto& m = store.get();
    std::vector<std::pair<int, bool>> list;
    for (const auto k : modtarget::slotsReaching (m, target))
    {
        list.emplace_back (k, false);
        for (const auto meta : modtarget::slotsReaching (m, Target::forSlot (k)))
            list.emplace_back (meta, true);
    }
    return list;
}

void SlotPanel::rebuild()
{
    for (auto& row : rows)
        for (auto* c : std::initializer_list<juce::Component*> { &row->sign, &row->amount, &row->power, &row->remove })
            removeChildComponent (c);
    rows.clear();

    shownRows = currentRows();
    const auto& theme = themeOf (*this);
    for (const auto& [slot, meta] : shownRows)
        rows.push_back (std::make_unique<Row> (*this, slot, meta, theme.modulationColour (store.get().slots[(size_t) slot].source)));
    shown = {};
    refresh();
    resized();
    repaint();
}

void SlotPanel::refresh()
{
    if (currentRows() != shownRows)
    {
        rebuild();
        return;
    }

    const auto& m = store.get();
    const auto& theme = themeOf (*this);
    for (auto& row : rows)
    {
        const auto& slot = m.slots[(size_t) row->slot];
        row->sign.setToggleState (slot.inverted, juce::dontSendNotification);
        row->amount.amount = slot.amount;
        row->amount.enabled = slot.enabled;
        row->amount.now = monitor.destinations[(size_t) slotDestination (row->slot)].load (std::memory_order_relaxed);
        row->amount.repaint();
        row->power.setIconColour (slot.enabled ? theme.modulationColour (slot.source) : theme.colours.textDim);
        row->sign.repaint();
    }
    if (m != shown)
    {
        shown = m;
        repaint();
    }
}

int SlotPanel::getPreferredHeight() const
{
    return firstRowCentre + rowStep * juce::jmax (0, (int) rows.size() - 1) + 13 + footerHeight + 6;
}

SlotPanel::RowControls SlotPanel::getRow (int index) const
{
    auto& row = *rows[(size_t) index];
    return { row.slot, row.meta, &row.sign, &row.amount, &row.power, &row.remove };
}

juce::PopupMenu SlotPanel::buildMoreMenu() const
{
    const auto& m = store.get();
    const auto& theme = themeOf (*this);
    juce::PopupMenu menu;
    for (const auto& row : rows)
    {
        if (row->meta)
            continue;
        const auto& slot = m.slots[(size_t) row->slot];
        juce::PopupMenu sources;
        for (int s = 0; s < maxSources; ++s)
        {
            if (! m.sourceExists (s) || s == slot.source)
                continue;
            juce::PopupMenu::Item item (modview::sourceName (s));
            item.itemID = moreMetaBase + 16 * row->slot + s;
            item.isTicked = m.findSlot (s, Target::forSlot (row->slot)) >= 0;
            item.image = modtarget::dotImage (theme.modulationColour (s));
            sources.addItem (std::move (item));
        }
        menu.addSubMenu ("Modular la cantidad de " + modview::sourceName (slot.source) + " con", sources, sources.getNumItems() > 0);
    }
    menu.addSeparator();
    menu.addItem (moreRemoveAll, "Quitar todas");
    return menu;
}

void SlotPanel::handleMoreMenuResult (int result)
{
    if (result == moreRemoveAll)
    {
        store.edit ([this] (Settings& m) { m.disconnect (target); });
    }
    else if (result >= moreMetaBase)
    {
        const auto slot = (result - moreMetaBase) / 16;
        const auto source = (result - moreMetaBase) % 16;
        store.edit ([slot, source] (Settings& m)
        {
            if (const auto existing = m.findSlot (source, Target::forSlot (slot)); existing >= 0)
                m.removeSlot (existing);
            else
                m.connect (source, Target::forSlot (slot));
        });
    }
    refresh();
}

juce::String SlotPanel::getFooter() const
{
    const auto& m = store.get();
    for (const auto& row : rows)
        if (row->meta)
        {
            const auto& meta = m.slots[(size_t) row->slot];
            const auto& modulated = m.slots[(size_t) juce::jlimit (0, maxSlots - 1, meta.target.index)];
            return modview::sourceName (meta.source) + " modula la cantidad de " + modview::sourceName (modulated.source);
        }
    return text ("\xc2\xb1: sube o baja \xc2\xb7 la barra: cu\xc3\xa1nto \xc2\xb7 \xe2\x8b\xaf: modular la cantidad");
}

void SlotPanel::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (c.elevated);
    g.fillRoundedRectangle (bounds, theme.metrics.radiusCard);
    g.setColour (c.borderStrong);
    g.drawRoundedRectangle (bounds, theme.metrics.radiusCard, 1.0f);

    const auto& m = store.get();
    g.setColour (c.textMuted);
    g.setFont (theme.label());
    g.drawText (modtarget::targetName (m, target).toUpperCase(), juce::Rectangle<int> (12, 7, getWidth() - 50, 14),
                juce::Justification::centredLeft, true);
    g.setColour (c.border);
    g.fillRect (8, headerHeight - 1, getWidth() - 16, 1);

    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto& row = *rows[i];
        const auto& slot = m.slots[(size_t) row.slot];
        const auto cy = (float) (firstRowCentre + rowStep * (int) i);
        auto x = 12.0f + (row.meta ? (float) indent : 0.0f);
        if (row.meta)
        {
            g.setColour (c.textDim);
            g.setFont (theme.ui (12.0f));
            g.drawText (text ("\xe2\x86\xb3"), juce::Rectangle<float> (x - 14.0f, cy - 8.0f, 14.0f, 16.0f), juce::Justification::centred,
                        false);
        }
        x += 26.0f;
        const auto colour = theme.modulationColour (slot.source);
        g.setColour (slot.enabled ? colour : c.textDim);
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ x + 3.0f, cy }));
        g.setColour (slot.enabled ? c.text : c.textMuted);
        g.setFont (theme.ui (11.5f));
        g.drawText (modview::sourceName (slot.source), juce::Rectangle<float> (x + 11.0f, cy - 8.0f, (float) barX - x - 13.0f, 16.0f),
                    juce::Justification::centredLeft, true);
        g.setFont (theme.mono (10.5f));
        g.drawText (format::number (slot.amount * 100.0f, 0) + " %", juce::Rectangle<float> ((float) barX + barWidth + 2.0f, cy - 8.0f, 34.0f, 16.0f),
                    juce::Justification::centredRight, false);
    }

    g.setColour (c.textDim);
    g.setFont (theme.ui (10.5f));
    g.drawText (getFooter(), juce::Rectangle<int> (12, getHeight() - footerHeight - 4, getWidth() - 24, footerHeight),
                juce::Justification::centredLeft, true);
}

void SlotPanel::resized()
{
    more->setBounds (getWidth() - 34, 4, 24, 20);
    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto& row = *rows[i];
        const auto cy = firstRowCentre + rowStep * (int) i;
        const auto x = 12 + (row.meta ? indent : 0);
        row.sign.setBounds (x, cy - 9, 18, 18);
        row.amount.setBounds (barX - 4, cy - 8, barWidth + 8, 16);
        row.power.setBounds (getWidth() - 36, cy - 9, 18, 18);
        row.remove.setBounds (getWidth() - 19, cy - 9, 16, 18);
    }
}

} // namespace pm::ui
